#include "comms/http_server.h"
#include "comms/wifi_manager.h"
#include <SPIFFS.h>
#include <ArduinoJson.h>
#include <Update.h>
#include "config_manager.h"
#include "logger.h"
#include "core/system_core.h" // Added for getSensorsJson
#include "version.h"
#include "models/sources/modbus_scanner.h"
#include "core/pro_activation.h"
#include "core/tariff_helper.h"
#include <esp_netif.h>
#include "esp_netif_net_stack.h"
#include "lwip/etharp.h"

// ============================================================================
// Helper de diagnóstico: identifica o cliente de uma tentativa de login
// falhada pelo MAC (tabela ARP do lwIP). "?" se não for possível resolver.
// ============================================================================
static void getClientMac(IPAddress ip, char* out, size_t out_len) {
    strlcpy(out, "?", out_len);
    esp_netif_t* esp_if = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!esp_if) esp_if = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    if (!esp_if) return;
    struct netif* netif = (struct netif*)esp_netif_get_netif_impl(esp_if);
    if (!netif) return;

    ip4_addr_t ip4;
    if (ip4addr_aton(ip.toString().c_str(), &ip4) != 1) return;

    struct eth_addr* eth = nullptr;
    const ip4_addr_t* ip_ret = nullptr;
    if (etharp_find_addr(netif, &ip4, &eth, &ip_ret) >= 0 && eth) {
        snprintf(out, out_len, "%02X:%02X:%02X:%02X:%02X:%02X",
                 eth->addr[0], eth->addr[1], eth->addr[2],
                 eth->addr[3], eth->addr[4], eth->addr[5]);
    }
}

// Global scanner instance (PRO only)
static ModbusScanner g_modbus_scanner;

// PRO feature gate - returns 403 if not activated
#define PRO_GATE() do { \
    if (!g_pro_enabled) { \
        server_.send(403, "application/json", \
            "{\"status\":\"error\",\"message\":\"PRO not activated\",\"pro_required\":true}"); \
        return; \
    } \
} while(0)

// Make MQTT command callback visible
extern void handleMQTTCommand(const char* command, const char* payload);
extern SystemConfig g_config;

HTTPServer::HTTPServer() : server_(80) {
}

bool HTTPServer::clientAcceptsGzip() {
    String ae = server_.header("Accept-Encoding");
    return ae.indexOf("gzip") >= 0;
}

void HTTPServer::serveGzipFile(const char* gzPath, const char* fallbackPath, const char* mimeType) {
    // Always try .gz first — all modern browsers support gzip
    File f = SPIFFS.open(gzPath, "r");
    if (f) {
        server_.streamFile(f, mimeType);
        f.close();
        return;
    }
    // Fallback: try uncompressed
    if (fallbackPath) {
        File f2 = SPIFFS.open(fallbackPath, "r");
        if (f2) {
            server_.streamFile(f2, mimeType);
            f2.close();
            return;
        }
    }
    server_.send(404, "text/plain", "File not found");
}

bool HTTPServer::checkAuth() {
    extern SystemConfig g_config;
    extern SystemState g_system_state;
    uint32_t now = millis();
    
    // Rate limiting global — protege todos os endpoints autenticados contra flood (v2.0)
    if (!checkRateLimit()) return false;
    
    // No auth in SETUP mode (AP) — user needs unrestricted access to configure
    if (g_system_state.mode == OperationMode::SETUP) return true;
    
    // CSRF (v2.0): POSTs têm de incluir o header X-SolarDiverter.
    // Verificação ANTES do estado de auth — aplica-se mesmo com auth desativada.
    // Formulários/fetches cross-site não conseguem enviar headers custom sem CORS.
    // EXCEÇÃO (build 6): /update e /update-spiffs ficam isentos — um formulário
    // cross-site não consegue forjar os bytes de um ficheiro (upload-CSRF não é
    // praticável), e a isenção permite bootstrap remoto: UIs antigas (pré-v2.0,
    // sem o header) conseguem atualizar firmware/SPIFFS via DNS após um upgrade.
    if (server_.method() == HTTP_POST && !server_.hasHeader("X-SolarDiverter")) {
        String uri = server_.uri();
        bool ota_upload = (uri == "/update" || uri == "/update-spiffs");
        if (!ota_upload) {
            LOGW("AUTH", "POST rejected without security header: %s", server_.uri().c_str());
            server_.send(403, "application/json", "{\"status\":\"error\",\"message\":\"Security header missing\"}");
            return false;
        }
        LOGI("AUTH", "OTA upload sem header CSRF — permitido (bootstrap de UI antiga): %s", uri.c_str());
    }
    
    // Auth disabled
    if (!g_config.auth.enabled || strlen(g_config.auth.password) == 0) return true;
    
    // ========== BRUTE-FORCE PROTECTION (POR IP — build 11) ==========
    // Cada IP tem contador próprio: um cliente sem credenciais (bots, browsers sem
    // cache, scanners da internet) bloqueia-se a si próprio SEM bloquear os restantes.
    IPAddress client_ip = server_.client().remoteIP();
    AuthTracker* tracker = nullptr;
    int free_slot = -1;
    int oldest_slot = 0;
    uint32_t oldest_activity = 0xFFFFFFFF;
    for (int i = 0; i < MAX_AUTH_TRACKERS; i++) {
        AuthTracker& t = auth_trackers_[i];
        if (t.ip == client_ip) { tracker = &t; break; }
        if (t.ip == IPAddress(0, 0, 0, 0)) { if (free_slot < 0) free_slot = i; continue; }
        uint32_t act = (t.locked_until_ms > 0) ? t.locked_until_ms : t.first_failure_ms;
        if (act < oldest_activity) { oldest_activity = act; oldest_slot = i; }
    }
    if (!tracker) {
        // Novo IP: usar slot livre ou evicção do mais antigo
        int slot = (free_slot >= 0) ? free_slot : oldest_slot;
        tracker = &auth_trackers_[slot];
        tracker->ip = client_ip;
        tracker->failures = 0;
        tracker->first_failure_ms = 0;
        tracker->locked_until_ms = 0;
    }

    // Lockout ativo para este IP?
    if (tracker->locked_until_ms > 0) {
        if (now < tracker->locked_until_ms) {
            uint32_t remaining_s = (tracker->locked_until_ms - now) / 1000;
            char msg[80];
            snprintf(msg, sizeof(msg),
                     "Too many failed attempts from your IP. Try again in %lu seconds.", remaining_s);
            server_.send(429, "text/plain", msg);
            LOGW("AUTH", "Lockout ativo para %s — %lus restantes.", client_ip.toString().c_str(), remaining_s);
            return false;
        }
        // Lockout expired - reset
        tracker->locked_until_ms = 0;
        tracker->failures = 0;
        tracker->first_failure_ms = 0;
    }

    // Reset failure count if window has expired
    if (tracker->first_failure_ms > 0 && (now - tracker->first_failure_ms) > AUTH_FAILURE_WINDOW_MS) {
        tracker->failures = 0;
        tracker->first_failure_ms = 0;
    }
    // ========== END BRUTE-FORCE PROTECTION ==========

    // Check HTTP Basic Auth
    if (!server_.authenticate(g_config.auth.username, g_config.auth.password)) {
        // Record failure
        if (tracker->first_failure_ms == 0) {
            tracker->first_failure_ms = now;
        }
        tracker->failures++;

        // Diagnóstico (build 16): IP + MAC (ARP) + User-Agent + URI do pedido
        char mac_buf[20];
        getClientMac(client_ip, mac_buf, sizeof(mac_buf));
        String ua = server_.header("User-Agent");
        if (ua.length() > 90) ua = ua.substring(0, 90);

        LOGW("AUTH", "Failed login attempt %d/%d from %s [MAC %s] UA=%s URI=%s",
             tracker->failures, MAX_AUTH_FAILURES, client_ip.toString().c_str(),
             mac_buf, ua.c_str(), server_.uri().c_str());

        // Always delay on failure (slows down brute-force)
        delay(AUTH_FAIL_DELAY_MS);

        // Check if we should lock out
        if (tracker->failures >= MAX_AUTH_FAILURES) {
            tracker->locked_until_ms = now + AUTH_LOCKOUT_MS;
            LOGE("AUTH", "IP %s locked out for %ds (repeated failures).",
                 client_ip.toString().c_str(), AUTH_LOCKOUT_MS / 1000);
            server_.send(429, "text/plain", "Too many failed attempts from your IP. Locked out for 25 seconds.");
            return false;
        }

        server_.requestAuthentication(BASIC_AUTH, "SolarDiverter");
        return false;
    }

    // Successful login - reset failure count for this IP
    if (tracker->failures > 0) {
        LOGI("AUTH", "Successful login from %s after %d failures.",
             client_ip.toString().c_str(), tracker->failures);
        tracker->failures = 0;
        tracker->first_failure_ms = 0;
    }

    return true;
}

bool HTTPServer::checkRateLimit() {
    uint32_t now = millis();
    
    // If currently blocked, check if block period has expired
    if (blocked_until_ms_ > 0) {
        if (now < blocked_until_ms_) {
            server_.send(429, "text/plain", "Too Many Requests. Please wait.");
            return false;
        }
        blocked_until_ms_ = 0;  // Block expired
    }
    
    // Count requests in the last second
    uint8_t recent_count = 0;
    for (uint8_t i = 0; i < MAX_REQUESTS_PER_SECOND; i++) {
        if (now - request_timestamps_[i] < RATE_LIMIT_WINDOW_MS) {
            recent_count++;
        }
    }
    
    // Record this request
    request_timestamps_[request_index_] = now;
    request_index_ = (request_index_ + 1) % MAX_REQUESTS_PER_SECOND;
    
    // If over limit, block for 5 seconds
    if (recent_count >= MAX_REQUESTS_PER_SECOND) {
        blocked_until_ms_ = now + 5000;
        LOGW("HTTP", "Rate limit exceeded! Blocking for 5s.");
        server_.send(429, "text/plain", "Too Many Requests. Blocked for 5 seconds.");
        return false;
    }
    
    return true;
}

// v2.0 build 14: após um update SPIFFS a partição é uma imagem nova — remontar
// o filesystem e repor o /config.json guardado antes do update. Evita perder a
// config estendida (PV secundário, Boost, agendamentos, sensores...) que o NVS
// não guarda.
void HTTPServer::restoreSpiffsConfigBackup() {
    if (spiffs_config_backup_.length() == 0) return;

    SPIFFS.end();
    if (!SPIFFS.begin()) {
        LOGE("OTA", "Failed to remount SPIFFS after update — config.json will be recreated from NVS");
        spiffs_config_backup_ = "";
        return;
    }

    File f = SPIFFS.open("/config.json", "w");
    if (f) {
        f.print(spiffs_config_backup_);
        f.close();
        LOGI("OTA", "Restored /config.json (%d bytes) after SPIFFS update", spiffs_config_backup_.length());
    } else {
        LOGE("OTA", "Failed to write /config.json after SPIFFS update");
    }
    spiffs_config_backup_ = "";
}

void HTTPServer::sanitizeString(char* str, size_t max_len) {
    if (!str) return;
    
    // Remove/escape dangerous characters that could cause XSS or injection
    for (size_t i = 0; i < max_len && str[i] != '\0'; i++) {
        char c = str[i];
        // Remove: < > " ' & ` \\ and control characters
        if (c == '<' || c == '>' || c == '"' || c == '\'' || 
            c == '&' || c == '`' || c == '\\' || c < 32) {
            str[i] = '_';  // Replace with safe character
        }
    }
}

void HTTPServer::begin(WiFiManager* wifi_mgr) {
    wifi_mgr_ = wifi_mgr;
    
    // Configurar servidor para recolher headers críticos (incl. headers de segurança v2.0)
    const char* headerkeys[] = {"Host", "User-Agent", "Cookie", "Accept-Encoding", "X-SolarDiverter", "X-MD5", "Content-Type"};
    server_.collectHeaders(headerkeys, 7);

    server_.on("/", [this]() { handleRoot(); });
    server_.on("/status", [this]() { if (!checkAuth()) return; handleStatus(); });
    server_.on("/config", HTTP_GET, [this]() { if (!checkAuth()) return; handleConfig(); });
    server_.on("/config", HTTP_POST, [this]() { if (!checkAuth()) return; handleConfigPost(); });
    server_.on("/config/export", HTTP_GET, [this]() {
        if (!checkAuth()) return;
        String json;
        ConfigManager::toJson(g_config, json);
        server_.sendHeader("Content-Disposition", "attachment; filename=\"diverter-config.json\"");
        server_.send(200, "application/json", json);
    });
    server_.on("/config/import", HTTP_POST, [this]() {
        if (!checkAuth()) return;
        if (!server_.hasArg("plain")) {
            server_.send(400, "application/json", "{\"status\":\"error\",\"message\":\"No body\"}");
            return;
        }
        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, server_.arg("plain"));
        if (err) {
            server_.send(400, "application/json", "{\"status\":\"error\",\"message\":\"Invalid JSON\"}");
            return;
        }
        // Re-use existing load logic by serializing back to string and loading
        String tmp;
        serializeJson(doc, tmp);
        SystemConfig newCfg;
        if (ConfigManager::fromJson(tmp, newCfg)) {
            g_config = newCfg;
            ConfigManager::saveImmediate(g_config);
            server_.send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Config imported\"}");
            g_system_state.restart_required = true;
            g_system_state.restart_request_time = millis();
        } else {
            server_.send(422, "application/json", "{\"status\":\"error\",\"message\":\"Config parse failed\"}");
        }
    });
    server_.on("/setup_config", HTTP_POST, [this]() {
        // Auth in NORMAL mode — in SETUP/AP mode checkAuth() returns true automatically
        if (!checkAuth()) return;
        handleSetupConfig();
    });
    server_.on("/scan", HTTP_GET, [this]() { handleScan(); });
    server_.on("/api/sensors/scan", HTTP_GET, [this]() { if (!checkAuth()) return; handleScanSensors(); });
    server_.on("/api/logs", HTTP_GET, [this]() { if (!checkAuth()) return; handleLogs(); });
    
    // Captive Portal Probes (Common across Android/iOS/Windows)
    // Only redirect in SETUP mode, otherwise return proper "yes internet" responses
    server_.on("/generate_204", [this]() { 
        extern SystemState g_system_state;
        if (g_system_state.mode == OperationMode::SETUP) {
            handleCaptivePortal();
        } else {
            server_.send(204, "", ""); // Android expects 204 No Content
        }
    });
    server_.on("/fwlink", [this]() { 
        extern SystemState g_system_state;
        if (g_system_state.mode == OperationMode::SETUP) {
            handleCaptivePortal();
        } else {
            server_.send(200, "text/html", "Microsoft Connect Test");
        }
    });
    server_.on("/redirect", [this]() { 
        extern SystemState g_system_state;
        if (g_system_state.mode == OperationMode::SETUP) {
            handleCaptivePortal();
        } else {
            server_.send(200, "text/html", "Microsoft NCSI");
        }
    });
    server_.on("/hotspot-detect.html", [this]() { 
        extern SystemState g_system_state;
        if (g_system_state.mode == OperationMode::SETUP) {
            handleCaptivePortal();
        } else {
            server_.send(200, "text/html", "<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>");
        }
    });
    server_.on("/canonical.html", [this]() { 
        extern SystemState g_system_state;
        if (g_system_state.mode == OperationMode::SETUP) {
            handleCaptivePortal();
        } else {
            server_.send(200, "text/html", "<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>");
        }
    });
    server_.on("/success.txt", [this]() { server_.send(200, "text/plain", "success"); });
    server_.on("/ncsi.txt", [this]() { 
        extern SystemState g_system_state;
        if (g_system_state.mode == OperationMode::SETUP) {
            handleCaptivePortal();
        } else {
            server_.send(200, "text/plain", "Microsoft NCSI");
        }
    });
    // Windows 10/11 connectivity check
    server_.on("/connecttest.txt", [this]() { 
        extern SystemState g_system_state;
        if (g_system_state.mode == OperationMode::SETUP) {
            handleCaptivePortal();
        } else {
            server_.send(200, "text/plain", "Microsoft Connect Test");
        }
    });
    server_.on("/wpad.dat", [this]() { server_.send(404, "text/plain", ""); });

    // Favicon - small inline SVG sun icon
    server_.on("/favicon.ico", [this]() {
        static const char favicon_svg[] PROGMEM = 
            "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'>"
            "<circle cx='16' cy='16' r='8' fill='%23FFA500'/>"
            "<g stroke='%23FFA500' stroke-width='2'>"
            "<line x1='16' y1='2' x2='16' y2='7'/>"
            "<line x1='16' y1='25' x2='16' y2='30'/>"
            "<line x1='2' y1='16' x2='7' y2='16'/>"
            "<line x1='25' y1='16' x2='30' y2='16'/>"
            "</g></svg>";
        server_.send(200, "image/svg+xml", favicon_svg);
    });

    server_.on("/restart", HTTP_POST, [this]() {
        if (!checkAuth()) return;
        server_.send(200, "application/json", "{\"status\":\"ok\"}");
        extern SystemState g_system_state;
        g_system_state.restart_required = true;
        g_system_state.restart_request_time = millis();
    });
    
    // Factory Reset
    server_.on("/factory_reset", HTTP_POST, [this]() {
        if (!checkAuth()) return;
        server_.send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Factory reset initiated\"}");
        // Deferred restart: let main loop handle it after response is flushed
        NVSConfig::erase();
        ConfigManager::resetToDefaults(g_config);
        ConfigManager::save(g_config);
        extern SystemState g_system_state;
        g_system_state.restart_required = true;
        g_system_state.restart_request_time = millis();
    });
    
    // OTA Firmware Update
    server_.on("/update", HTTP_POST, [this]() {
        if (!checkAuth()) return;
        // Resposta final após upload
        if (ota_auth_failed_) {
            ota_auth_failed_ = false;  // Reset flag
            server_.send(401, "application/json", "{\"status\":\"error\",\"message\":\"Unauthorized\"}");
        } else if (!ota_fw_upload_started_) {
            // v2.0: POST sem ficheiro não reinicia o dispositivo
            server_.send(400, "application/json", "{\"status\":\"error\",\"message\":\"No file received\"}");
        } else if (Update.hasError()) {
            server_.send(500, "application/json", "{\"status\":\"error\",\"message\":\"Update failed\"}");
        } else {
            server_.send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Update successful\"}");
            delay(1000);
            ESP.restart();
        }
    }, [this]() {
        // v2.0: o WebServer também invoca o handler de upload pelo caminho RAW
        // (canRaw=true quando há ufn) para POSTs sem multipart. Nesse caminho
        // server_.upload() é inválido e upload.status lê memória indefinida
        // (podia valer UPLOAD_FILE_START e iniciar um flash fantasma).
        if (!server_.header("Content-Type").startsWith("multipart/")) return;
        
        // Handler de upload (chamado múltiplas vezes durante o upload)
        HTTPUpload& upload = server_.upload();
        
        // Skip all processing if auth already failed
        if (ota_auth_failed_) return;
        
        if (upload.status == UPLOAD_FILE_START) {
            // Auth check BEFORE writing any firmware data
            if (!checkAuth()) {
                LOGE("OTA", "Unauthorized upload attempt rejected");
                ota_auth_failed_ = true;
                Update.abort();
                return;
            }
            // v2.0 build 6: com auth DESATIVADA o upload é permitido (bootstrap
            // remoto de UIs antigas pré-v2.0 via DNS). Com auth ATIVA, o
            // checkAuth() acima já validou as credenciais Basic.
            LOGI("OTA", "Update starting: %s", upload.filename.c_str());
            
            // v2.0: verificação de integridade MD5 quando o cliente envia X-MD5
            String md5 = server_.header("X-MD5");
            if (md5.length() == 32) {
                Update.setMD5(md5.c_str());
                LOGI("OTA", "MD5 verification enabled");
            }
            ota_fw_upload_started_ = true;
            
            // Iniciar update com tamanho máximo disponível
            if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
                LOGE("OTA", "Update.begin() failed: %s", Update.errorString());
            }
        } 
        else if (upload.status == UPLOAD_FILE_WRITE) {
            // Escrever dados do firmware
            if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
                LOGE("OTA", "Update.write() failed: %s", Update.errorString());
            }
        } 
        else if (upload.status == UPLOAD_FILE_END) {
            // Finalizar update
            if (Update.end(true)) {
                LOGI("OTA", "Update complete: %u bytes", upload.totalSize);
            } else {
                LOGE("OTA", "Update.end() failed: %s", Update.errorString());
            }
        } 
        else if (upload.status == UPLOAD_FILE_ABORTED) {
            Update.abort();
            LOGE("OTA", "Update aborted");
        }
    });

    // OTA SPIFFS Update
    server_.on("/update-spiffs", HTTP_POST, [this]() {
        if (!checkAuth()) return;
        if (ota_auth_failed_) {
            ota_auth_failed_ = false;  // Reset flag
            server_.send(401, "application/json", "{\"status\":\"error\",\"message\":\"Unauthorized\"}");
        } else if (!ota_spiffs_upload_started_) {
            // v2.0: POST sem ficheiro não reinicia o dispositivo
            server_.send(400, "application/json", "{\"status\":\"error\",\"message\":\"No file received\"}");
        } else if (Update.hasError()) {
            server_.send(500, "application/json", "{\"status\":\"error\",\"message\":\"SPIFFS Update failed\"}");
        } else {
            // v2.0 build 14: o update substitui TODA a partição SPIFFS — restaurar
            // /config.json (config estendida: PV secundário, Boost, agendamentos...)
            restoreSpiffsConfigBackup();
            server_.send(200, "application/json", "{\"status\":\"ok\",\"message\":\"SPIFFS Update successful\"}");
            delay(1000);
            ESP.restart();
        }
    }, [this]() {
        // v2.0: guard contra o caminho RAW (POST sem multipart) — ver comentário no /update
        if (!server_.header("Content-Type").startsWith("multipart/")) return;
        
        HTTPUpload& upload = server_.upload();
        
        // Skip all processing if auth already failed
        if (ota_auth_failed_) return;
        
        if (upload.status == UPLOAD_FILE_START) {
            if (!checkAuth()) {
                LOGE("OTA", "Unauthorized SPIFFS upload attempt rejected");
                ota_auth_failed_ = true;
                Update.abort();
                return;
            }
            // v2.0 build 6: com auth DESATIVADA o upload é permitido (bootstrap
            // remoto de UIs antigas pré-v2.0 via DNS). Com auth ATIVA, o
            // checkAuth() acima já validou as credenciais Basic.
            LOGI("OTA", "SPIFFS Update starting: %s", upload.filename.c_str());

            // v2.0 build 14: guardar /config.json em RAM antes de a partição
            // ser apagada pelo update (a config completa só vive no SPIFFS;
            // o NVS guarda apenas os campos críticos)
            spiffs_config_backup_ = "";
            if (SPIFFS.exists("/config.json")) {
                File f = SPIFFS.open("/config.json", "r");
                if (f) {
                    spiffs_config_backup_ = f.readString();
                    f.close();
                    LOGI("OTA", "Backed up /config.json (%d bytes) before SPIFFS update",
                         spiffs_config_backup_.length());
                } else {
                    LOGE("OTA", "Could not open /config.json for backup");
                }
            }
            
            // v2.0: verificação de integridade MD5 quando o cliente envia X-MD5
            String md5 = server_.header("X-MD5");
            if (md5.length() == 32) {
                Update.setMD5(md5.c_str());
                LOGI("OTA", "MD5 verification enabled");
            }
            ota_spiffs_upload_started_ = true;
            
            // Initialize SPIFFS update (U_SPIFFS for filesystem partition)
            if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_SPIFFS)) {
                LOGE("OTA", "SPIFFS Update.begin() failed: %s", Update.errorString());
            }
        } 
        else if (upload.status == UPLOAD_FILE_WRITE) {
            if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
                LOGE("OTA", "SPIFFS Update.write() failed: %s", Update.errorString());
            }
        } 
        else if (upload.status == UPLOAD_FILE_END) {
            if (Update.end(true)) {
                LOGI("OTA", "SPIFFS Update complete: %u bytes", upload.totalSize);
            } else {
                LOGE("OTA", "SPIFFS Update.end() failed: %s", Update.errorString());
            }
        } 
        else if (upload.status == UPLOAD_FILE_ABORTED) {
            Update.abort();
            LOGE("OTA", "SPIFFS Update aborted");
        }
    });
    
    // Servir ficheiros estáticos do SPIFFS (gzip compressed with fallback)
    server_.on("/i18n.json", [this]() {
        server_.sendHeader("Access-Control-Allow-Origin", "*");
        server_.sendHeader("Cache-Control", "max-age=3600");
        serveGzipFile("/i18n.json.gz", "/i18n.json", "application/json");
    });
    
    server_.on("/style.css", [this]() {
        server_.sendHeader("Cache-Control", "no-cache, must-revalidate");
        serveGzipFile("/style.css.gz", "/style.css", "text/css");
    });

    server_.on("/setup.html", [this]() {
        serveGzipFile("/setup.html.gz", "/setup.html", "text/html");
    });
    
    server_.on("/tz.json", [this]() {
        server_.sendHeader("Access-Control-Allow-Origin", "*");
        server_.sendHeader("Cache-Control", "max-age=86400");
        serveGzipFile("/tz.json.gz", "/tz.json", "application/json");
    });

    server_.on("/script.js", [this]() {
        server_.sendHeader("Cache-Control", "no-cache, must-revalidate");
        serveGzipFile("/script.js.gz", "/script.js", "application/javascript");
    });

    server_.on("/inverter_profiles.json", [this]() {
        server_.sendHeader("Access-Control-Allow-Origin", "*");
        server_.sendHeader("Cache-Control", "max-age=86400");
        serveGzipFile("/inverter_profiles.json.gz", "/inverter_profiles.json", "application/json");
    });

    // ==== MODBUS SCANNER (PRO) - Async ====
    server_.on("/api/modbus_scanner/slaves", HTTP_POST, [this]() {
        if (!checkAuth()) return;
        PRO_GATE();
        
        if (g_modbus_scanner.isScanning()) {
            server_.send(409, "application/json", "{\"error\":\"Scan already in progress\"}");
            return;
        }
        
        if (!server_.hasArg("plain")) {
            server_.send(400, "application/json", "{\"error\":\"No body provided\"}");
            return;
        }
        
        String body = server_.arg("plain");
        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, body);
        if (err) {
            server_.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
            return;
        }
        
        ModbusScanConfig config;
        strlcpy(config.ip, doc["ip"] | "192.168.1.1", sizeof(config.ip));
        config.port = doc["port"] | 502;
        config.timeout_ms = doc["timeout_ms"] | 2000;
        config.slave_id_start = doc["slave_start"] | 1;
        config.slave_id_end = doc["slave_end"] | 247;
        config.delay_between_reads_ms = doc["delay_ms"] | 100;
        
        IPAddress test_ip;
        if (!test_ip.fromString(config.ip)) {
            server_.send(400, "application/json", "{\"error\":\"Invalid IP address\"}");
            return;
        }
        
        g_modbus_scanner.setConfig(config);
        
        LOGI("SCANNER", "Starting async slave scan %d-%d on %s:%d", 
             config.slave_id_start, config.slave_id_end, config.ip, config.port);
        
        if (g_modbus_scanner.startAsyncSlaveScan()) {
            server_.send(200, "application/json", "{\"status\":\"started\",\"type\":\"slaves\"}");
        } else {
            server_.send(500, "application/json", "{\"error\":\"Failed to start scan task\"}");
        }
    });
    
    server_.on("/api/modbus_scanner/registers", HTTP_POST, [this]() {
        if (!checkAuth()) return;
        PRO_GATE();
        
        if (g_modbus_scanner.isScanning()) {
            server_.send(409, "application/json", "{\"error\":\"Scan already in progress\"}");
            return;
        }
        
        if (!server_.hasArg("plain")) {
            server_.send(400, "application/json", "{\"error\":\"No body provided\"}");
            return;
        }
        
        String body = server_.arg("plain");
        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, body);
        if (err) {
            server_.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
            return;
        }
        
        ModbusScanConfig config;
        strlcpy(config.ip, doc["ip"] | "192.168.1.1", sizeof(config.ip));
        config.port = doc["port"] | 502;
        config.timeout_ms = doc["timeout_ms"] | 1000;
        config.register_start = doc["reg_start"] | 0;
        config.register_end = doc["reg_end"] | 100;
        config.scan_holding = doc["scan_holding"] | true;
        config.scan_input = doc["scan_input"] | true;
        config.detect_32bit = doc["detect_32bit"] | true;
        config.delay_between_reads_ms = doc["delay_ms"] | 50;
        
        IPAddress test_ip;
        if (!test_ip.fromString(config.ip)) {
            server_.send(400, "application/json", "{\"error\":\"Invalid IP address\"}");
            return;
        }
        
        g_modbus_scanner.setConfig(config);
        
        uint8_t slave_id = doc["slave_id"] | 1;
        String regTypeStr = doc["reg_type"] | "holding";
        ScanRegType reg_type = (regTypeStr == "input") ? ScanRegType::INPUT_REG : ScanRegType::HOLDING;
        
        LOGI("SCANNER", "Starting async register scan slave=%d type=%s regs=%d-%d on %s:%d", 
             slave_id, reg_type == ScanRegType::INPUT_REG ? "INPUT" : "HOLDING",
             config.register_start, config.register_end, config.ip, config.port);
        
        if (g_modbus_scanner.startAsyncRegisterScan(slave_id, reg_type, config.register_start, config.register_end)) {
            server_.send(200, "application/json", "{\"status\":\"started\",\"type\":\"registers\"}");
        } else {
            server_.send(500, "application/json", "{\"error\":\"Failed to start scan task\"}");
        }
    });
    
    server_.on("/api/modbus_scanner/progress", HTTP_GET, [this]() {
        if (!checkAuth()) return;
        PRO_GATE();
        server_.send(200, "application/json", g_modbus_scanner.progressToJson());
    });
    
    server_.on("/api/modbus_scanner/results", HTTP_GET, [this]() {
        if (!checkAuth()) return;
        PRO_GATE();
        if (g_modbus_scanner.isScanning()) {
            server_.send(202, "application/json", "{\"status\":\"scanning\"}");
            return;
        }
        if (g_modbus_scanner.getLastScanType() == AsyncScanType::SLAVES) {
            server_.send(200, "application/json", g_modbus_scanner.slaveResultsToJson());
        } else if (g_modbus_scanner.getLastScanType() == AsyncScanType::REGISTERS) {
            server_.send(200, "application/json", g_modbus_scanner.registerResultsToJson());
        } else {
            server_.send(200, "application/json", "{\"status\":\"no_results\"}");
        }
    });
    
    server_.on("/api/modbus_scanner/cancel", HTTP_POST, [this]() {
        if (!checkAuth()) return;
        PRO_GATE();
        g_modbus_scanner.cancel();
        server_.send(200, "application/json", "{\"status\":\"cancelled\"}");
    });

    // PRO Activation - Chip ID
    server_.on("/chip-id", HTTP_GET, [this]() {
        char chip_id[13];
        get_chip_id_hex(chip_id);
        String json = "{\"chip_id\":\"" + String(chip_id) + "\"}";
        server_.send(200, "application/json", json);
    });

    // PRO Activation - Activate
    server_.on("/activate", HTTP_POST, [this]() {
        if (!checkAuth()) return;
        if (!server_.hasArg("plain")) {
            server_.send(400, "application/json", "{\"status\":\"error\",\"message\":\"Missing body\"}");
            return;
        }
        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, server_.arg("plain"));
        if (err || !doc.containsKey("key")) {
            server_.send(400, "application/json", "{\"status\":\"error\",\"message\":\"Invalid JSON or missing key\"}");
            return;
        }
        const char* key = doc["key"];
        if (!key || strlen(key) < 10) {
            server_.send(400, "application/json", "{\"status\":\"error\",\"message\":\"Key too short\"}");
            return;
        }
        if (verify_activation(key)) {
            save_activation_to_nvs(key);
            g_pro_enabled = true;
            g_system_state.pro_enabled = true;
            server_.send(200, "application/json", "{\"status\":\"ok\",\"message\":\"PRO activated!\"}");
        } else {
            server_.send(403, "application/json", "{\"status\":\"error\",\"message\":\"Invalid activation key\"}");
        }
    });

    // === Energy History API ===
    server_.on("/api/energy_history", HTTP_GET, [this]() {
        if (!checkAuth()) return;
        JsonDocument doc;
        
        doc["energy_today_kwh"] = g_system_state.energy_today_wh / 1000.0f;
        doc["energy_hour_wh"] = g_system_state.energy_accumulator_wh;
        
        // Tariff period
        doc["tariff_period"] = static_cast<int>(g_system_state.current_tariff_period);
        doc["tariff_heating"] = g_system_state.tariff_heating_active;
        
        // Boost state
        doc["boost_active"] = g_system_state.boost_active;
        doc["boost_duration_min"] = g_system_state.boost_duration_min;  // always publish for slider sync
        doc["boost_duty_pct"] = g_system_state.boost_duty_pct;          // always publish for slider sync
        if (g_system_state.boost_active) {
            uint32_t remaining_s = (g_system_state.boost_end_ms > millis()) ? 
                                   (g_system_state.boost_end_ms - millis()) / 1000 : 0;
            doc["boost_remaining_s"] = remaining_s;
        }
        
        // Hourly history (48 slots)
        JsonArray hourly = doc["hourly"].to<JsonArray>();
        uint8_t h_count = g_system_state.hourly_filled ? ENERGY_HOURLY_SLOTS : g_system_state.hourly_index;
        uint8_t h_start = g_system_state.hourly_filled ? g_system_state.hourly_index : 0;
        for (uint8_t i = 0; i < h_count; i++) {
            uint8_t idx = (h_start + i) % ENERGY_HOURLY_SLOTS;
            hourly.add(round(g_system_state.hourly_energy_wh[idx]));
        }
        
        // Daily history (30 slots) + date labels
        JsonArray daily = doc["daily"].to<JsonArray>();
        JsonArray daily_dates = doc["daily_dates"].to<JsonArray>();
        uint8_t d_count = g_system_state.daily_filled ? ENERGY_DAILY_SLOTS : g_system_state.daily_index;
        uint8_t d_start = g_system_state.daily_filled ? g_system_state.daily_index : 0;
        // Compute date labels retroactively from today
        struct tm tnow;
        bool has_time = getLocalTime(&tnow);
        for (uint8_t i = 0; i < d_count; i++) {
            uint8_t idx = (d_start + i) % ENERGY_DAILY_SLOTS;
            daily.add(round(g_system_state.daily_energy_wh[idx]));
            if (has_time) {
                // days ago: slot i=0 is oldest, i=d_count-1 is yesterday
                int days_ago = (int)d_count - 1 - (int)i;
                // subtract days_ago from today
                time_t t = mktime(&tnow) - (time_t)days_ago * 86400;
                struct tm ts; localtime_r(&t, &ts);
                char buf[6];
                snprintf(buf, sizeof(buf), "%02d/%02d", ts.tm_mday, ts.tm_mon + 1);
                daily_dates.add(buf);
            }
        }
        // Hourly timestamp (slot mais antigo, para labels de hora no JS)
        if (has_time && h_count > 0) {
            time_t t_hourly_oldest = mktime(&tnow) - (time_t)(h_count - 1) * 3600;
            doc["hourly_ts"] = (long long)t_hourly_oldest;
        }

        // SOC history (48 amostras × 30min = 24h), só incluir se há bateria configurada
        if (g_system_state.power.battery_soc > 0.0f || g_system_state.soc_history_filled || g_system_state.soc_history_index > 0) {
            JsonArray soc_arr = doc["soc"].to<JsonArray>();
            uint8_t s_count = g_system_state.soc_history_filled ? SOC_HISTORY_SLOTS : g_system_state.soc_history_index;
            uint8_t s_start = g_system_state.soc_history_filled ? g_system_state.soc_history_index : 0;
            for (uint8_t i = 0; i < s_count; i++) {
                uint8_t idx = (s_start + i) % SOC_HISTORY_SLOTS;
                float v = g_system_state.soc_history[idx];
                if (v < 0.0f) soc_arr.add(nullptr);
                else soc_arr.add((int)round(v));
            }
            doc["soc_current"] = (int)round(g_system_state.power.battery_soc);
        }

        // Power histories (192 amostras × 15min = 48h)
        if (g_system_state.power_history_filled || g_system_state.power_history_index > 0) {
            uint8_t p_count = g_system_state.power_history_filled ? POWER_HISTORY_SLOTS : g_system_state.power_history_index;
            uint8_t p_start = g_system_state.power_history_filled ? g_system_state.power_history_index : 0;
            JsonArray pwr_arr = doc["load_power"].to<JsonArray>();
            JsonArray pv_arr  = doc["pv_power"].to<JsonArray>();
            JsonArray grd_arr = doc["grid_power"].to<JsonArray>();
            bool has_water_sensor = (g_config.sensors.water_id[0] != '\0');
            JsonArray tw_arr = has_water_sensor ? doc["temp_water_history"].to<JsonArray>() : JsonArray{};
            // Per-channel arrays (only for enabled channels)
            JsonArray ch_arrs[4];
            JsonArray ch_meta = doc["channels_meta"].to<JsonArray>();
            for (uint8_t c = 0; c < 4; c++) {
                if (g_config.pwm.channels[c].enabled) {
                    JsonObject m = ch_meta.add<JsonObject>();
                    m["index"] = c;
                    m["name"]  = g_config.pwm.channels[c].name[0] ? g_config.pwm.channels[c].name : "";
                    m["rated_w"] = g_config.pwm.channels[c].rated_load_w;
                    char key[16];
                    snprintf(key, sizeof(key), "ch%u_power", (unsigned)c);
                    ch_arrs[c] = doc[key].to<JsonArray>();
                }
            }
            for (uint8_t i = 0; i < p_count; i++) {
                uint8_t idx = (p_start + i) % POWER_HISTORY_SLOTS;
                pwr_arr.add((int)round(g_system_state.power_history[idx]));
                pv_arr.add((int)round(g_system_state.pv_history[idx]));
                grd_arr.add((int)round(g_system_state.grid_history[idx]));
                if (has_water_sensor) {
                    float tw = g_system_state.temp_water_history[idx];
                    if (tw < 0.0f) tw_arr.add(nullptr); else tw_arr.add((float)((int)(tw * 10 + 0.5f)) / 10.0f);
                }
                for (uint8_t c = 0; c < 4; c++) {
                    if (g_config.pwm.channels[c].enabled) {
                        ch_arrs[c].add((int)round(g_system_state.power_history_ch[c][idx]));
                    }
                }
            }
            // Timestamp do slot mais antigo (para JS calcular labels reais de hora)
            struct tm tpow;
            if (getLocalTime(&tpow)) {
                time_t oldest = mktime(&tpow) - (time_t)(p_count - 1) * 15 * 60;
                doc["power_ts"] = (long long)oldest;
            }
        }
        
        String json;
        serializeJson(doc, json);
        server_.sendHeader("Cache-Control", "no-store");
        server_.send(200, "application/json", json);
    });

    // === Boost API ===
    server_.on("/api/boost", HTTP_POST, [this]() {
        if (!checkAuth()) return;
        if (!server_.hasArg("plain")) {
            server_.send(400, "application/json", "{\"status\":\"error\",\"message\":\"No body\"}");
            return;
        }
        JsonDocument doc;
        if (deserializeJson(doc, server_.arg("plain"))) {
            server_.send(400, "application/json", "{\"status\":\"error\",\"message\":\"Invalid JSON\"}");
            return;
        }
        
        int duration_min = doc["duration_min"] | 0;
        int duty_pct = doc["duty_pct"] | (int)g_system_state.boost_duty_pct;
        
        // v2.0 fix: duty 0% = boost sem efeito — tratar como cancelamento
        if (duration_min <= 0 || duty_pct <= 0) {
            // Cancel boost — restore previous mode for all channels in BOOST
            for (uint8_t i = 0; i < 4; i++) {
                if (g_config.pwm.channels[i].enabled && g_config.pwm.channels[i].mode == LoadMode::BOOST) {
                    g_config.pwm.channels[i].mode = g_system_state.ch_boost_prev_mode[i];
                    g_system_state.ch_boost_started_ms[i] = 0;
                }
            }
            if (g_system_state.boost_active) {
                g_config.pwm.mode = g_system_state.boost_prev_mode;
            }
            g_system_state.boost_active = false;
            g_system_state.boost_duty = 0;
            // v2.0 fix: persistir os modos restaurados (evita canais presos em BOOST no reboot)
            // v2.0.1 fix: gravar JÁ — o save diferido (30s) perdia as alterações
            // se houvesse reboot/corte de energia antes disso.
            ConfigManager::save(g_config);
            server_.send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Boost cancelled\"}");
            return;
        }
        
        if (duty_pct < 0) duty_pct = 0;
        if (duty_pct > 100) duty_pct = 100;
        if (duration_min > 480) duration_min = 480;
        
        // Save current mode before activating boost (only if not already in boost)
        if (!g_system_state.boost_active) {
            g_system_state.boost_prev_mode = g_config.pwm.mode;
        }
        g_system_state.boost_active = true;
        g_system_state.boost_end_ms = millis() + (uint32_t)duration_min * 60000;
        g_system_state.boost_duration_min = (uint16_t)duration_min;  // sync so MQTT state shows correct duration
        g_system_state.boost_duty_pct = (uint8_t)duty_pct;  // store original % (no rounding loss)
        g_system_state.boost_duty = (duty_pct * 255) / 100;
        
        // Persistir potência/duração globais do Boost (sobrevivem a reboot)
        g_config.boost_duty_pct = (uint8_t)duty_pct;
        g_config.boost_duration_min = (uint16_t)duration_min;
        // v2.0.1 fix: gravar JÁ — o save diferido (30s) perdia os valores se
        // houvesse reboot/corte de energia antes disso (voltava aos defaults).
        ConfigManager::save(g_config);
        
        // SYNC: Mirror BOOST to Channel 1 (Channel 1 is the legacy/primary channel)
        if (g_config.pwm.channels[0].enabled) {
            // Save prev mode before entering BOOST
            if (g_config.pwm.channels[0].mode != LoadMode::BOOST) {
                g_system_state.ch_boost_prev_mode[0] = g_config.pwm.channels[0].mode;
            }
            g_config.pwm.channels[0].mode = LoadMode::BOOST;
            g_config.pwm.channels[0].boost_duration_min = duration_min;
            g_config.pwm.channels[0].boost_duty = (uint8_t)((duty_pct * 255) / 100);  // store as 0-255
            g_system_state.ch_boost_started_ms[0] = millis();
        }
        
        server_.send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Boost activated\"}");
    });

    server_.onNotFound([this]() { handleNotFound(); });
    
    server_.begin();
}

void HTTPServer::handleClient() {
    server_.handleClient();
    checkPendingRestart();
}

void HTTPServer::updateSystemState(const SystemState& state) {
    last_state_ = state; // Sincroniza o estado do sistema
}

void HTTPServer::handleRoot() {
    extern SystemState g_system_state;
    
    if (g_system_state.mode == OperationMode::SETUP) {
        // Redirecionar se o Host não for o IP do ESP32 (Captive Portal Detection)
        String host = server_.hostHeader();
        // Remover porta se presente (ex: "192.168.4.1:80" → "192.168.4.1")
        int colonIdx = host.indexOf(':');
        if (colonIdx > 0) host = host.substring(0, colonIdx);
        if (host != "" && host != "192.168.4.1" && host != "solardiverter.local") {
            // Usar HTML redirect em vez de HTTP 302 para evitar problemas com Windows NCSI
            String html = R"(<!DOCTYPE html>
<html><head>
<meta charset='utf-8'>
<meta http-equiv='refresh' content='0; url=http://192.168.4.1/'>
<script>window.location.href='http://192.168.4.1/';</script>
</head><body>
<p>A redirecionar para <a href='http://192.168.4.1/'>SolarDiverter Setup</a>...</p>
</body></html>)";
            server_.send(200, "text/html", html);
            return;
        }

        if (SPIFFS.exists("/setup.html.gz")) {
            File f = SPIFFS.open("/setup.html.gz", "r");
            server_.streamFile(f, "text/html");
            f.close();
            return;
        }
        if (SPIFFS.exists("/setup.html")) {
            File f = SPIFFS.open("/setup.html", "r");
            server_.streamFile(f, "text/html");
            f.close();
            return;
        }
    }

    // Auth check for NORMAL mode (index.html)
    if (!checkAuth()) return;

    server_.sendHeader("Cache-Control", "no-cache, must-revalidate");
    if (SPIFFS.exists("/index.html.gz")) {
        File f = SPIFFS.open("/index.html.gz", "r");
        server_.streamFile(f, "text/html");
        f.close();
    } else if (SPIFFS.exists("/index.html")) {
        File f = SPIFFS.open("/index.html", "r");
        server_.streamFile(f, "text/html");
        f.close();
    } else {
        // Fallback para string se o ficheiro não existir
        String html = R"(
<!DOCTYPE html>
<html>
<head>
    <meta charset='utf-8'>
    <meta name='viewport' content='width=device-width,initial-scale=1'>
    <title>SolarDiverter - Error</title>
</head>
<body>
    <h1>SolarDiverter</h1>
    <p>Erro: index.html não encontrado no SPIFFS.</p>
    <p><a href='/config'>Configuração</a></p>
</body>
</html>
        )";
        server_.send(200, "text/html", html);
    }
}

void HTTPServer::handleStatus() {
    g_system_state.last_http_served_ms = millis();
    JsonDocument doc;
    doc["wifi_connected"] = g_system_state.wifi_connected; // Atualiza diretamente do estado global
    doc["mqtt_connected"] = last_state_.mqtt_connected;
    doc["solar_power"] = last_state_.power.solar_production_w;
    doc["grid_power"] = last_state_.power.grid_power_w;
    // Leituras próprias da fonte principal (pinça 1 = rede, pinça 2 = PV)
    doc["source_grid_w"] = last_state_.power.source_grid_w;
    doc["source_pv_w"] = last_state_.power.source_pv_w;
    doc["battery_soc"] = last_state_.power.battery_soc;
    doc["battery_power"] = last_state_.power.battery_power_w;
    doc["excess_power"] = last_state_.power.excess_power_w;
    doc["load_power"] = last_state_.power.load_power_w;
    doc["house_power"] = last_state_.power.house_power_w;
    doc["pwm_duty"] = last_state_.ch_duty[0];  // Use Channel 1 duty (not legacy global)
    doc["temp_water"] = last_state_.sensors.temp_water;
    doc["temp_triac"] = last_state_.sensors.temp_triac;
    doc["temp_env"] = last_state_.sensors.temp_env;
    doc["temp_extra"] = last_state_.sensors.temp_extra;
    doc["extra_sensor_name"] = g_config.sensors.extra_name;
    doc["temp_extra2"] = last_state_.sensors.temp_extra2;
    doc["extra2_sensor_name"] = g_config.sensors.extra2_name;
    doc["extra2_sensor_error"] = last_state_.sensors.extra2_sensor_error;
    doc["temp_extra3"] = last_state_.sensors.temp_extra3;
    doc["extra3_sensor_name"] = g_config.sensors.extra3_name;
    doc["extra3_sensor_error"] = last_state_.sensors.extra3_sensor_error;
    doc["temp_extra4"] = last_state_.sensors.temp_extra4;
    doc["extra4_sensor_name"] = g_config.sensors.extra4_name;
    doc["extra4_sensor_error"] = last_state_.sensors.extra4_sensor_error;
    doc["temp_extra5"] = last_state_.sensors.temp_extra5;
    doc["extra5_sensor_name"] = g_config.sensors.extra5_name;
    doc["extra5_sensor_error"] = last_state_.sensors.extra5_sensor_error;
    doc["uptime_ms"] = last_state_.uptime_ms;
    doc["last_reset_reason"] = last_state_.last_reset_reason;
    
    // Incluir o modo atual para o frontend saber quando muda externamente (botão)
    // Precisamos de aceder à g_config porque o modo está la e não apenas no system_state
    // system_state tem mode 'OperationMode', mas o user quer saber LoadMode (pwm.mode)
    extern SystemConfig g_config;
    doc["pwm_mode"] = static_cast<int>(g_config.pwm.mode);
    
    // Fonte de dados configurada
    doc["source_type"] = g_config.source.type;
    doc["source_ip"] = g_config.source.ip;
    doc["profile_id"] = g_config.source.profile_id;
    doc["sems_plant_id"] = g_config.source.sems_plant_id;

    // Secondary PV sources status (PRO)
    doc["source_pv1_enabled"] = g_config.source_pv1_enabled;
    doc["source_pv2_enabled"] = g_config.source_pv2_enabled;
    if (g_config.source_pv1_enabled) {
        JsonObject pv1 = doc["source_pv1_status"].to<JsonObject>();
        pv1["type"] = g_config.source_pv1.type;
        pv1["ip"] = g_config.source_pv1.ip;
        pv1["profile_id"] = g_config.source_pv1.profile_id;
        pv1["power_w"] = last_state_.power.pv1_power_w;
        pv1["error"] = last_state_.power.pv1_error;
        pv1["fresh"] = last_state_.power.pv1_fresh;
    }
    if (g_config.source_pv2_enabled) {
        JsonObject pv2 = doc["source_pv2_status"].to<JsonObject>();
        pv2["type"] = g_config.source_pv2.type;
        pv2["ip"] = g_config.source_pv2.ip;
        pv2["profile_id"] = g_config.source_pv2.profile_id;
        pv2["power_w"] = last_state_.power.pv2_power_w;
        pv2["error"] = last_state_.power.pv2_error;
        pv2["fresh"] = last_state_.power.pv2_fresh;
    }

    // AC-coupled battery source status (PRO)
    doc["source_battery_enabled"] = g_config.source_battery_enabled;
    if (g_config.source_battery_enabled) {
        JsonObject batt = doc["source_battery_status"].to<JsonObject>();
        batt["type"] = g_config.source_battery.type;
        batt["ip"]   = g_config.source_battery.ip;
        batt["soc"]  = last_state_.power.battery_soc;
        batt["power_w"] = last_state_.power.battery_power_w;
        batt["error"]   = last_state_.power.ac_battery_error;
    }

    // Load Meter status (PRO)
    doc["load_meter_enabled"]       = g_config.load_meter_enabled;
    doc["load_power_from_meter"]    = last_state_.power.load_power_from_meter;
    doc["schedule_active"] = last_state_.schedule_active;
    doc["min_temp_safety_active"] = last_state_.min_temp_safety_active;
    doc["data_timeout"] = last_state_.data_timeout;  // True if no data for 30s
    doc["thermal_cutoff"] = last_state_.thermal_cutoff;  // True if TRIAC overtemp
    doc["schedule_sensor_fail"] = last_state_.schedule_sensor_fail;  // Schedule wants temp but sensor failed
    doc["source_error"] = last_state_.source_error;  // True if data source has comm errors
    doc["source_failures"] = last_state_.source_consecutive_failures;  // Consecutive failure count
    doc["thermostat_open"] = last_state_.thermostat_open;  // True if thermostat saturation detected
    
    // Energy history
    doc["energy_today_kwh"] = last_state_.energy_today_wh / 1000.0f;
    doc["energy_hour_wh"] = last_state_.energy_accumulator_wh;
    
    // Boost state
    doc["boost_active"] = last_state_.boost_active;
    doc["boost_duration_min"] = last_state_.boost_duration_min;  // always publish for slider sync
    doc["boost_duty_pct"] = last_state_.boost_duty_pct;          // always publish for slider sync
    if (last_state_.boost_active && last_state_.boost_end_ms > millis()) {
        doc["boost_remaining_s"] = (last_state_.boost_end_ms - millis()) / 1000;
    }
    
    // Tariff state
    doc["tariff_period"] = static_cast<int>(last_state_.current_tariff_period);
    doc["tariff_heating"] = last_state_.tariff_heating_active;
    
    // Dados por fase (sistemas trifásicos)
    doc["has_phase_data"] = last_state_.power.has_phase_data;
    if (last_state_.power.has_phase_data) {
        doc["phase1_power"] = last_state_.power.phase1_power_w;
        doc["phase2_power"] = last_state_.power.phase2_power_w;
        doc["phase3_power"] = last_state_.power.phase3_power_w;
        doc["phase_margin"] = last_state_.power.phase_margin_w;
    }
    
    // System Time
    struct tm timeinfo;
    if(getLocalTime(&timeinfo)){
        char timeString[32];
        char dateString[32];
        strftime(timeString, sizeof(timeString), "%H:%M:%S", &timeinfo);
        strftime(dateString, sizeof(dateString), "%d/%m/%Y", &timeinfo);
        doc["time"] = timeString;
        doc["date"] = dateString;
        doc["weekday"] = timeinfo.tm_wday; // 0=Dom, 1=Seg, ..., 6=Sab
    } else {
        doc["time"] = "--:--:--";
        doc["date"] = "--/--/----";
        doc["weekday"] = -1;
    }

    // Enviar dados de rede atuais para pré-preenchimento
    if (WiFi.status() == WL_CONNECTED) {
        doc["ip"] = WiFi.localIP().toString();
        doc["gateway"] = WiFi.gatewayIP().toString();
        doc["subnet"] = WiFi.subnetMask().toString();
        doc["dns1"] = WiFi.dnsIP(0).toString();
        doc["dns2"] = WiFi.dnsIP(1).toString();
    }
    
    // Firmware version info
    doc["firmware_version"] = SOLARDIVERTER_VERSION;
    doc["build_date"] = SOLARDIVERTER_BUILD_DATE;
    doc["build_time"] = SOLARDIVERTER_BUILD_TIME;
    
    // Combined build timestamp for easy reading
    char build_str[32];
    snprintf(build_str, sizeof(build_str), "%s %s", SOLARDIVERTER_BUILD_DATE, SOLARDIVERTER_BUILD_TIME);
    doc["build"] = build_str;
    doc["build_number"] = SOLARDIVERTER_BUILD_NUMBER;
    
    // Hardware chip ID (eFuse MAC - permanent, survives reflash)
    uint64_t efuse_mac = ESP.getEfuseMac();
    char chip_id[18];
    snprintf(chip_id, sizeof(chip_id), "%04x%08x",
             (uint16_t)(efuse_mac >> 32), (uint32_t)efuse_mac);
    doc["chip_id"] = chip_id;
    // Build full display name: "<device_name> <LAST4>" e.g. "SolarDiverter EB4C"
    {
        char dev_suffix[5];
        const char* cs = chip_id + strlen(chip_id) - 4;
        for (int i = 0; i < 4; i++) dev_suffix[i] = toupper((unsigned char)cs[i]);
        dev_suffix[4] = '\0';
        char full_name[56];
        snprintf(full_name, sizeof(full_name), "%s %s",
                 g_config.device_name[0] ? g_config.device_name : "SolarDiverter",
                 dev_suffix);
        doc["device_name"] = full_name;
    }
    doc["pro_enabled"] = g_system_state.pro_enabled;
    
    // Sensor health status
    doc["sensors_found"] = last_state_.sensors.sensors_found;
    doc["water_sensor_error"] = last_state_.sensors.water_sensor_error;
    doc["triac_sensor_error"] = last_state_.sensors.triac_sensor_error;
    doc["env_sensor_error"] = last_state_.sensors.env_sensor_error;
    doc["extra_sensor_error"] = last_state_.sensors.extra_sensor_error;
    doc["water_sensor_configured"] = (g_config.sensors.water_id[0] != '\0');
    doc["triac_sensor_configured"] = (g_config.sensors.triac_id[0] != '\0');
    doc["env_sensor_configured"] = (g_config.sensors.env_id[0] != '\0');
    doc["extra_sensor_configured"] = (g_config.sensors.extra_id[0] != '\0');
    doc["extra2_sensor_configured"] = (g_config.sensors.extra2_id[0] != '\0');
    doc["extra3_sensor_configured"] = (g_config.sensors.extra3_id[0] != '\0');
    doc["extra4_sensor_configured"] = (g_config.sensors.extra4_id[0] != '\0');
    doc["extra5_sensor_configured"] = (g_config.sensors.extra5_id[0] != '\0');
    
    // Per-channel status (v1.4.0+)
    JsonArray channels = doc["channels"].to<JsonArray>();
    for (uint8_t i = 0; i < 4; i++) {
        JsonObject ch = channels.add<JsonObject>();
        ch["id"] = i;
        ch["enabled"] = g_config.pwm.channels[i].enabled;
        ch["name"] = g_config.pwm.channels[i].name;
        ch["duty"] = last_state_.ch_duty[i];                     // 0-255
        ch["duty_pct"] = (uint8_t)roundf((last_state_.ch_duty[i] * 100.0f) / 255.0f);  // 0-100%, rounded
        ch["power_w"] = round(last_state_.channel_power_now[i]); // Potência instantânea (W)
        ch["mode"] = static_cast<int>(g_config.pwm.channels[i].mode);
        ch["temp_sensor_role"] = g_config.pwm.channels[i].temp_sensor_role;
        
        // Add temperature value based on sensor role
        if (strlen(g_config.pwm.channels[i].temp_sensor_role) > 0) {
            if (strcmp(g_config.pwm.channels[i].temp_sensor_role, "water") == 0) {
                ch["temp_value"] = last_state_.sensors.temp_water;
                ch["temp_error"] = last_state_.sensors.water_sensor_error;
            } else if (strcmp(g_config.pwm.channels[i].temp_sensor_role, "triac") == 0) {
                ch["temp_value"] = last_state_.sensors.temp_triac;
                ch["temp_error"] = last_state_.sensors.triac_sensor_error;
            } else if (strcmp(g_config.pwm.channels[i].temp_sensor_role, "env") == 0) {
                ch["temp_value"] = last_state_.sensors.temp_env;
                ch["temp_error"] = last_state_.sensors.env_sensor_error;
            } else if (strcmp(g_config.pwm.channels[i].temp_sensor_role, "extra") == 0) {
                ch["temp_value"] = last_state_.sensors.temp_extra;
                ch["temp_error"] = last_state_.sensors.extra_sensor_error;
            } else if (strcmp(g_config.pwm.channels[i].temp_sensor_role, "extra2") == 0) {
                ch["temp_value"] = last_state_.sensors.temp_extra2;
                ch["temp_error"] = last_state_.sensors.extra2_sensor_error;
            } else if (strcmp(g_config.pwm.channels[i].temp_sensor_role, "extra3") == 0) {
                ch["temp_value"] = last_state_.sensors.temp_extra3;
                ch["temp_error"] = last_state_.sensors.extra3_sensor_error;
            } else if (strcmp(g_config.pwm.channels[i].temp_sensor_role, "extra4") == 0) {
                ch["temp_value"] = last_state_.sensors.temp_extra4;
                ch["temp_error"] = last_state_.sensors.extra4_sensor_error;
            } else if (strcmp(g_config.pwm.channels[i].temp_sensor_role, "extra5") == 0) {
                ch["temp_value"] = last_state_.sensors.temp_extra5;
                ch["temp_error"] = last_state_.sensors.extra5_sensor_error;
            }
        }
    }
    
    String json;
    serializeJson(doc, json);
    
    // Prevent caching of dynamic status data
    server_.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
    server_.sendHeader("Pragma", "no-cache");
    server_.send(200, "application/json", json);
}

void HTTPServer::handleConfig() {
    JsonDocument doc;
    doc["device_name"] = g_config.device_name;
    
    doc["ntp_server"] = g_config.ntp_server;
    doc["timezone"] = g_config.timezone;
    doc["language"] = g_config.language;
    doc["ui_theme"] = g_config.ui_theme;
    
    // All 4 schedules configurable regardless of PRO status
    int maxSched = 4;
    JsonArray sched = doc["schedules"].to<JsonArray>();
    for (int i = 0; i < maxSched; i++) {
        JsonObject s = sched.add<JsonObject>();
        s["enabled"] = g_config.schedules[i].enabled;
        s["start_hour"] = g_config.schedules[i].start_hour;
        s["start_min"] = g_config.schedules[i].start_min;
        s["end_hour"] = g_config.schedules[i].end_hour;
        s["end_min"] = g_config.schedules[i].end_min;
        s["pwm_duty"] = g_config.schedules[i].pwm_duty;
        s["temp_min"] = g_config.schedules[i].temp_min;
        s["temp_max"] = g_config.schedules[i].temp_max;
        s["days"] = g_config.schedules[i].days;
        s["use_temp_sensor"] = g_config.schedules[i].use_temp_sensor;
        s["use_auto_on_tmax"] = g_config.schedules[i].use_auto_on_tmax;
        s["channel_id"] = g_config.schedules[i].channel_id;
    }

    doc["wifi_ssid"] = g_config.wifi.ssid;
    doc["wifi_ssid_backup"] = g_config.wifi.ssid_backup;
    doc["wifi_dhcp"] = g_config.wifi.dhcp;
    doc["wifi_static_ip"] = g_config.wifi.static_ip;
    doc["wifi_gateway"] = g_config.wifi.gateway;
    doc["wifi_subnet"] = g_config.wifi.subnet;
    doc["wifi_dns1"] = g_config.wifi.dns1;
    doc["wifi_dns2"] = g_config.wifi.dns2;
    doc["shelly_em_ip"] = g_config.shelly_em.ip;
    doc["shelly_em_enabled"] = g_config.shelly_em.enabled;
    doc["shelly_3em_ip"] = g_config.shelly_3em.ip;
    doc["shelly_3em_enabled"] = g_config.shelly_3em.enabled;
    // Phase config always exposed (configurable without PRO, execution gated in firmware)
    {
        doc["shelly_3em_phase_mode"] = static_cast<int>(g_config.shelly_3em.phase_mode);
        doc["shelly_3em_diverter_phase"] = g_config.shelly_3em.diverter_phase;
        doc["shelly_3em_diverter_phase_max_w"] = g_config.shelly_3em.diverter_phase_max_w;
        doc["shelly_3em_phase_protection"] = g_config.shelly_3em.phase_protection_enabled;
        // Aliases for Shelly Pro 3EM Gen2/Gen3 UI section (shares same config struct)
        doc["shelly_pro_3em_phase_mode"] = static_cast<int>(g_config.shelly_3em.phase_mode);
        doc["shelly_pro_3em_diverter_phase"] = g_config.shelly_3em.diverter_phase;
        doc["shelly_pro_3em_diverter_phase_max_w"] = g_config.shelly_3em.diverter_phase_max_w;
        doc["shelly_pro_3em_phase_protection"] = g_config.shelly_3em.phase_protection_enabled;
    }
    doc["onofre_han_ip"] = g_config.onofre_han.ip;
    doc["onofre_han_enabled"] = g_config.onofre_han.enabled;
    
    // Modular Source
    JsonObject source = doc["source"].to<JsonObject>();
    source["type"] = g_config.source.type;
    source["profile_id"] = g_config.source.profile_id;
    source["ip"] = g_config.source.ip;
    source["port"] = g_config.source.port;
    source["modbus_id"] = g_config.source.modbus_id;
    source["grid_reg"] = g_config.source.grid_reg;
    source["pv_reg"] = g_config.source.pv_reg;
    source["soc_reg"] = g_config.source.soc_reg;
    source["batt_power_reg"] = g_config.source.batt_power_reg;
    source["phase_count"] = g_config.source.phase_count;
    source["grid_reg_l2"] = g_config.source.grid_reg_l2;
    source["grid_reg_l3"] = g_config.source.grid_reg_l3;
    source["load_reg"] = g_config.source.load_reg;
    source["load_reg_l2"] = g_config.source.load_reg_l2;
    source["load_reg_l3"] = g_config.source.load_reg_l3;
    source["scale_factor"] = g_config.source.scale_factor;
    source["username"] = g_config.source.username;
    // Security: Don't expose password in API response
    source["password"] = strlen(g_config.source.password) > 0 ? "********" : "";
    source["is_rtu_over_tcp"] = g_config.source.is_rtu_over_tcp;
    source["use_input_registers"] = g_config.source.use_input_registers;
    source["use_32bit_registers"] = g_config.source.use_32bit_registers;
    source["swap_words"] = g_config.source.swap_words;
    source["soc_scale_10"] = g_config.source.soc_scale_10;
    source["use_solarman_v5"] = g_config.source.use_solarman_v5;
    source["logger_sn"] = g_config.source.logger_sn;
    source["sems_plant_id"] = g_config.source.sems_plant_id;
    source["rx_pin"] = g_config.source.rx_pin;
    source["tx_pin"] = g_config.source.tx_pin;
    source["de_pin"] = g_config.source.de_pin;
    // MQTT Source topics
    source["mqtt_broker"] = g_config.source.mqtt_broker;
    source["mqtt_port"] = g_config.source.mqtt_port;
    source["mqtt_topic_grid"] = g_config.source.mqtt_topic_grid;
    source["mqtt_topic_solar"] = g_config.source.mqtt_topic_solar;
    source["mqtt_topic_battery"] = g_config.source.mqtt_topic_battery;
    source["mqtt_topic_soc"] = g_config.source.mqtt_topic_soc;
    source["mqtt_user"] = g_config.source.mqtt_user;
    // Security: Don't expose MQTT password in API response
    source["mqtt_pass"] = strlen(g_config.source.mqtt_pass) > 0 ? "********" : "";
    source["invert_battery_sign"] = g_config.source.invert_battery_sign;
    
    // Also expose profile_id at top level for easier JS access
    doc["profile_id"] = g_config.source.profile_id;

    // Secondary PV sources (PRO)
    doc["source_pv1_enabled"] = g_config.source_pv1_enabled;
    doc["source_pv2_enabled"] = g_config.source_pv2_enabled;
    {
        JsonObject o = doc["source_pv1"].to<JsonObject>();
        ConfigManager::saveSourceToJson(o, g_config.source_pv1);
        o["password"] = strlen(g_config.source_pv1.password) > 0 ? "********" : "";
        o["mqtt_pass"] = strlen(g_config.source_pv1.mqtt_pass) > 0 ? "********" : "";
    }
    {
        JsonObject o = doc["source_pv2"].to<JsonObject>();
        ConfigManager::saveSourceToJson(o, g_config.source_pv2);
        o["password"] = strlen(g_config.source_pv2.password) > 0 ? "********" : "";
        o["mqtt_pass"] = strlen(g_config.source_pv2.mqtt_pass) > 0 ? "********" : "";
    }

    // AC-coupled battery source (PRO)
    doc["source_battery_enabled"] = g_config.source_battery_enabled;
    {
        JsonObject o = doc["source_battery"].to<JsonObject>();
        ConfigManager::saveSourceToJson(o, g_config.source_battery);
    }

    // Load Meter (PRO)
    doc["load_meter_enabled"]  = g_config.load_meter_enabled;
    doc["load_meter_ip"]       = g_config.load_meter_ip;
    doc["load_meter_username"] = g_config.load_meter_username;
    doc["load_meter_password"] = strlen(g_config.load_meter_password) > 0 ? "********" : "";

    // Modbus fields (legacy)
    doc["modbus_baud"] = g_config.inversor.baud_rate;
    doc["modbus_tcp_ip"] = g_config.inversor.tcp_ip;
    doc["modbus_tcp_port"] = g_config.inversor.tcp_port;
    
    doc["data_source"] = static_cast<int>(g_config.data_source);
    doc["excess_power_threshold_w"] = g_config.excess_power_threshold_w;
    doc["hysteresis_w"] = g_config.hysteresis_w;
    doc["min_battery_soc"] = g_config.min_battery_soc;
    doc["battery_priority_mode"] = g_config.battery_priority_mode;
    doc["battery_discharge_threshold_w"] = g_config.battery_discharge_threshold_w;
    doc["thermostat_detect_enabled"] = g_config.thermostat_detect_enabled;
    doc["thermostat_grid_export_w"] = g_config.thermostat_grid_export_w;
    doc["thermostat_soc_max"] = g_config.thermostat_soc_max;
    doc["thermostat_pwm_min_pct"] = g_config.thermostat_pwm_min_pct;
    doc["pwm_mode"] = static_cast<int>(g_config.pwm.mode);
    doc["pwm_manual_duty"] = g_config.pwm.manual_duty;
    doc["pwm_max_duty"] = g_config.pwm.max_duty;
    doc["pwm_rated_load_w"] = g_config.pwm.rated_load_w;
    doc["max_import_power_w"] = g_config.pwm.max_grid_power_w;
    doc["pwm_frequency"] = g_config.pwm.frequency;
    doc["pwm_phase_shift"] = g_config.pwm.phase_shift_enabled;
    doc["pwm_cascade_enabled"] = g_config.pwm.cascade_enabled;
    
    // PWM Multi-channel: all 4 channels configurable regardless of PRO
    int maxCh = 4;
    JsonArray pwm_channels = doc["pwm_channels"].to<JsonArray>();
    const uint8_t pwm_pins[] = {25, 26, 33, 5};
    for (int i = 0; i < maxCh; i++) {
        JsonObject ch = pwm_channels.add<JsonObject>();
        ch["channel"] = i;
        ch["pin"] = pwm_pins[i];
        ch["enabled"] = g_config.pwm.channels[i].enabled;
        ch["name"] = g_config.pwm.channels[i].name;
        ch["frequency"] = g_config.pwm.channels[i].frequency;
        ch["mode"] = static_cast<int>(g_config.pwm.channels[i].mode);
        ch["ch_mode"] = static_cast<int>(g_config.pwm.channels[i].mode);
        ch["ch_manual_duty"] = g_config.pwm.channels[i].manual_duty;
        ch["auto_start_ch"]  = g_config.pwm.channels[i].auto_start_ch;
        ch["auto_start_pct"] = g_config.pwm.channels[i].auto_start_pct;
        ch["boost_duration_min"] = g_config.pwm.channels[i].boost_duration_min;
        ch["boost_duty"] = g_config.pwm.channels[i].boost_duty;
        // boost_remaining_sec: computed at request time from runtime state
        if (g_config.pwm.channels[i].mode == LoadMode::BOOST &&
            g_config.pwm.channels[i].boost_duration_min > 0 &&
            g_system_state.ch_boost_started_ms[i] > 0) {
            uint32_t elapsed_ms = millis() - g_system_state.ch_boost_started_ms[i];
            uint32_t total_ms = (uint32_t)g_config.pwm.channels[i].boost_duration_min * 60000u;
            ch["boost_remaining_sec"] = (elapsed_ms < total_ms) ? (int32_t)((total_ms - elapsed_ms) / 1000u) : 0;
        } else {
            ch["boost_remaining_sec"] = -1;
        }
        ch["manual_duty"] = g_config.pwm.channels[i].manual_duty;
        ch["max_duty"] = g_config.pwm.channels[i].max_duty;
        ch["min_duty"] = g_config.pwm.channels[i].min_duty;
        ch["rated_load_w"] = g_config.pwm.channels[i].rated_load_w;
        ch["ramp_time_ms"] = g_config.pwm.channels[i].ramp_time_ms;
        ch["order"] = g_config.pwm.channels[i].order;
        ch["spillover_on_pct"] = g_config.pwm.channels[i].spillover_on_pct;
        ch["spillover_off_pct"] = g_config.pwm.channels[i].spillover_off_pct;
        // v1.3.0 per-channel temperature control
        ch["temp_sensor_role"] = g_config.pwm.channels[i].temp_sensor_role;
        ch["temp_min_enabled"] = g_config.pwm.channels[i].temp_min_enabled;
        ch["temp_min_C"] = g_config.pwm.channels[i].temp_min_C;
        ch["temp_min_duty"] = g_config.pwm.channels[i].temp_min_duty;
        ch["temp_max_enabled"] = g_config.pwm.channels[i].temp_max_enabled;
        ch["temp_max_C"] = g_config.pwm.channels[i].temp_max_C;
        ch["temp_hysteresis_C"] = g_config.pwm.channels[i].temp_hysteresis_C;
        // v1.3.0 banda AUTO/MANUAL
        ch["auto_band_enabled"]   = g_config.pwm.channels[i].auto_band_enabled;
        ch["auto_band_min_C"]     = g_config.pwm.channels[i].auto_band_min_C;
        ch["auto_band_max_C"]     = g_config.pwm.channels[i].auto_band_max_C;
        ch["manual_band_enabled"] = g_config.pwm.channels[i].manual_band_enabled;
        ch["manual_band_min_C"]   = g_config.pwm.channels[i].manual_band_min_C;
        ch["manual_band_max_C"]   = g_config.pwm.channels[i].manual_band_max_C;
    }
    
    doc["display_timeout_s"] = g_config.display_timeout_s;

    JsonObject sensors = doc["sensors"].to<JsonObject>();
    sensors["water_id"] = g_config.sensors.water_id;
    sensors["triac_id"] = g_config.sensors.triac_id;
    sensors["env_id"] = g_config.sensors.env_id;
    sensors["env_name"] = g_config.sensors.env_name;
    sensors["extra_id"] = g_config.sensors.extra_id;
    sensors["extra_name"] = g_config.sensors.extra_name;
    sensors["extra2_id"] = g_config.sensors.extra2_id;
    sensors["extra2_name"] = g_config.sensors.extra2_name;
    sensors["extra3_id"] = g_config.sensors.extra3_id;
    sensors["extra3_name"] = g_config.sensors.extra3_name;
    sensors["extra4_id"] = g_config.sensors.extra4_id;
    sensors["extra4_name"] = g_config.sensors.extra4_name;
    sensors["extra5_id"] = g_config.sensors.extra5_id;
    sensors["extra5_name"] = g_config.sensors.extra5_name;
    sensors["one_wire_pin"] = g_config.sensors.one_wire_pin;
    sensors["triac_max_temp"] = g_config.sensors.triac_max_temp;

    // Min temp safety settings
    doc["min_temp_enabled"] = g_config.min_temp_enabled;
    doc["min_temp_water"] = g_config.min_temp_water;
    doc["min_temp_hysteresis"] = g_config.min_temp_hysteresis;
    doc["min_temp_pwm"] = (g_config.min_temp_pwm * 100 + 127) / 255;
    doc["min_temp_override_all"] = g_config.min_temp_override_all;

    // Temperature band control settings
    doc["auto_temp_band_enabled"] = g_config.auto_temp_band_enabled;
    doc["auto_temp_min"] = g_config.auto_temp_min;
    doc["auto_temp_max"] = g_config.auto_temp_max;
    doc["manual_temp_band_enabled"] = g_config.manual_temp_band_enabled;
    doc["manual_temp_min"] = g_config.manual_temp_min;
    doc["manual_temp_max"] = g_config.manual_temp_max;

    // MQTT main config (top-level)
    doc["mqtt_broker"] = g_config.mqtt.broker;
    doc["mqtt_port"] = g_config.mqtt.port;
    doc["mqtt_username"] = g_config.mqtt.username;
    // Security: Don't expose MQTT password in API response
    doc["mqtt_password"] = strlen(g_config.mqtt.password) > 0 ? "********" : "";
    doc["mqtt_enabled"] = g_config.mqtt.enabled;

    // Auth config
    doc["auth_enabled"] = g_config.auth.enabled;
    doc["auth_username"] = g_config.auth.username;
    // Don't send password back for security - send empty or placeholder
    doc["auth_password"] = "";

    // DuckDNS config
    doc["duckdns_enabled"] = g_config.duckdns.enabled;
    doc["duckdns_subdomain"] = g_config.duckdns.subdomain;
    doc["duckdns_token"] = "";  // Don't send token back
    doc["duckdns_interval_min"] = g_config.duckdns.interval_min;

    // Tariff config
    JsonObject tariff = doc["tariff"].to<JsonObject>();
    tariff["type"] = static_cast<int>(g_config.tariff.type);
    tariff["vazio_start_hour"] = g_config.tariff.vazio_start_hour;
    tariff["vazio_start_min"] = g_config.tariff.vazio_start_min;
    tariff["vazio_end_hour"] = g_config.tariff.vazio_end_hour;
    tariff["vazio_end_min"] = g_config.tariff.vazio_end_min;
    tariff["super_vazio_start_hour"] = g_config.tariff.super_vazio_start_hour;
    tariff["super_vazio_start_min"] = g_config.tariff.super_vazio_start_min;
    tariff["super_vazio_end_hour"] = g_config.tariff.super_vazio_end_hour;
    tariff["super_vazio_end_min"] = g_config.tariff.super_vazio_end_min;
    tariff["ponta1_start_hour"] = g_config.tariff.ponta1_start_hour;
    tariff["ponta1_start_min"] = g_config.tariff.ponta1_start_min;
    tariff["ponta1_end_hour"] = g_config.tariff.ponta1_end_hour;
    tariff["ponta1_end_min"] = g_config.tariff.ponta1_end_min;
    tariff["ponta2_start_hour"] = g_config.tariff.ponta2_start_hour;
    tariff["ponta2_start_min"] = g_config.tariff.ponta2_start_min;
    tariff["ponta2_end_hour"] = g_config.tariff.ponta2_end_hour;
    tariff["ponta2_end_min"] = g_config.tariff.ponta2_end_min;
    tariff["force_heat_vazio"] = g_config.tariff.force_heat_vazio;
    tariff["vazio_pwm"] = (g_config.tariff.vazio_pwm * 100) / 255;
    tariff["vazio_temp_max"] = g_config.tariff.vazio_temp_max;
    tariff["force_heat_super_vazio"] = g_config.tariff.force_heat_super_vazio;
    tariff["super_vazio_pwm"] = (g_config.tariff.super_vazio_pwm * 100) / 255;
    tariff["super_vazio_temp_max"] = g_config.tariff.super_vazio_temp_max;
    tariff["limit_ponta"] = g_config.tariff.limit_ponta;
    tariff["ponta_max_pwm"] = (g_config.tariff.ponta_max_pwm * 100) / 255;

    String response;
    serializeJson(doc, response);
    server_.send(200, "application/json", response);
}

void HTTPServer::handleConfigPost() {
    if (server_.hasArg("plain")) {
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, server_.arg("plain"));
        
        if (!error) {
            {
                // v2.0: sanitizar campos de texto renderizados na UI (XSS)
                char tmp[64];
                strlcpy(tmp, doc["device_name"] | g_config.device_name, sizeof(tmp));
                sanitizeString(tmp, sizeof(tmp));
                strlcpy(g_config.device_name, tmp, sizeof(g_config.device_name));
            }
            {
                char tmp[64];
                strlcpy(tmp, doc["ntp_server"] | g_config.ntp_server, sizeof(tmp));
                sanitizeString(tmp, sizeof(tmp));
                strlcpy(g_config.ntp_server, tmp, sizeof(g_config.ntp_server));
            }
            strlcpy(g_config.timezone, doc["timezone"] | g_config.timezone, sizeof(g_config.timezone));
            strlcpy(g_config.language, doc["language"] | g_config.language, sizeof(g_config.language));
            if (!doc["ui_theme"].isNull()) {
                const char* th = doc["ui_theme"];
                if (strcmp(th, "light") == 0 || strcmp(th, "dark") == 0) {
                    strlcpy(g_config.ui_theme, th, sizeof(g_config.ui_theme));
                }
            }
            
            // Auth config (v2.0: validação de segurança)
            bool wantAuthEnabled = doc["auth_enabled"] | g_config.auth.enabled;
            if (!doc["auth_username"].isNull()) {
                char tmp[32];
                strlcpy(tmp, doc["auth_username"], sizeof(tmp));
                sanitizeString(tmp, sizeof(tmp));
                strlcpy(g_config.auth.username, tmp, sizeof(g_config.auth.username));
            }
            if (!doc["auth_password"].isNull()) {
                const char* pw = doc["auth_password"];
                // Only update if not the placeholder
                if (strcmp(pw, "********") != 0) {
                    if (strlen(pw) < 8) {
                        server_.send(400, "application/json", "{\"status\":\"error\",\"message\":\"Password must be at least 8 characters\"}");
                        return;
                    }
                    strlcpy(g_config.auth.password, pw, sizeof(g_config.auth.password));
                }
            }
            if (wantAuthEnabled && strlen(g_config.auth.password) == 0) {
                server_.send(400, "application/json", "{\"status\":\"error\",\"message\":\"Define a password before enabling authentication\"}");
                return;
            }
            g_config.auth.enabled = wantAuthEnabled;

            // DuckDNS config
            if (!doc["duckdns_enabled"].isNull()) g_config.duckdns.enabled = doc["duckdns_enabled"].as<bool>();
            if (!doc["duckdns_subdomain"].isNull()) {
                char tmp[48];
                strlcpy(tmp, doc["duckdns_subdomain"], sizeof(tmp));
                sanitizeString(tmp, sizeof(tmp));
                strlcpy(g_config.duckdns.subdomain, tmp, sizeof(g_config.duckdns.subdomain));
            }
            if (!doc["duckdns_token"].isNull()) {
                const char* tk = doc["duckdns_token"];
                if (strlen(tk) > 0) {
                    strlcpy(g_config.duckdns.token, tk, sizeof(g_config.duckdns.token));
                }
            }
            if (!doc["duckdns_interval_min"].isNull()) g_config.duckdns.interval_min = doc["duckdns_interval_min"].as<uint16_t>();
            
            if (doc["schedules"].is<JsonArray>()) {
                JsonArray sched = doc["schedules"];
                // All 4 schedules configurable regardless of PRO status
                int maxSched = 4;
                for (int i = 0; i < maxSched && i < (int)sched.size(); i++) {
                    g_config.schedules[i].enabled = sched[i]["enabled"] | false;
                    g_config.schedules[i].start_hour = sched[i]["start_hour"] | 0;
                    g_config.schedules[i].start_min = sched[i]["start_min"] | 0;
                    g_config.schedules[i].end_hour = sched[i]["end_hour"] | 0;
                    g_config.schedules[i].end_min = sched[i]["end_min"] | 0;
                    g_config.schedules[i].pwm_duty = sched[i]["pwm_duty"] | 178;
                    g_config.schedules[i].temp_min = sched[i]["temp_min"] | 45.0f;
                    g_config.schedules[i].temp_max = sched[i]["temp_max"] | 60.0f;
                    g_config.schedules[i].days = sched[i]["days"] | 0x7F;
                    g_config.schedules[i].use_temp_sensor = sched[i]["use_temp_sensor"] | true;
                    g_config.schedules[i].use_auto_on_tmax = sched[i]["use_auto_on_tmax"] | false;
                    g_config.schedules[i].channel_id = sched[i]["channel_id"] | 0;
                }
            }
            
            // Configurar Tempo com novo fuso
            setenv("TZ", g_config.timezone, 1);
            tzset();

            strlcpy(g_config.wifi.ssid, doc["wifi_ssid"] | g_config.wifi.ssid, sizeof(g_config.wifi.ssid));
            
            if (!doc["wifi_pass"].isNull()) {
                strlcpy(g_config.wifi.password, doc["wifi_pass"], sizeof(g_config.wifi.password));
            }
            
            strlcpy(g_config.wifi.ssid_backup, doc["wifi_ssid_backup"] | g_config.wifi.ssid_backup, sizeof(g_config.wifi.ssid_backup));
            if (!doc["wifi_pass_backup"].isNull()) {
                strlcpy(g_config.wifi.password_backup, doc["wifi_pass_backup"], sizeof(g_config.wifi.password_backup));
            }

            g_config.wifi.dhcp = doc["wifi_dhcp"] | g_config.wifi.dhcp;
            strlcpy(g_config.wifi.static_ip, doc["wifi_static_ip"] | g_config.wifi.static_ip, sizeof(g_config.wifi.static_ip));
            strlcpy(g_config.wifi.gateway, doc["wifi_gateway"] | g_config.wifi.gateway, sizeof(g_config.wifi.gateway));
            strlcpy(g_config.wifi.subnet, doc["wifi_subnet"] | g_config.wifi.subnet, sizeof(g_config.wifi.subnet));
            strlcpy(g_config.wifi.dns1, doc["wifi_dns1"] | g_config.wifi.dns1, sizeof(g_config.wifi.dns1));
            strlcpy(g_config.wifi.dns2, doc["wifi_dns2"] | g_config.wifi.dns2, sizeof(g_config.wifi.dns2));

            strlcpy(g_config.shelly_em.ip, doc["shelly_em_ip"] | g_config.shelly_em.ip, sizeof(g_config.shelly_em.ip));
            g_config.shelly_em.enabled = doc["shelly_em_enabled"] | g_config.shelly_em.enabled;

            strlcpy(g_config.shelly_3em.ip, doc["shelly_3em_ip"] | g_config.shelly_3em.ip, sizeof(g_config.shelly_3em.ip));
            g_config.shelly_3em.enabled = doc["shelly_3em_enabled"] | g_config.shelly_3em.enabled;
            
            // Shelly 3EM Phase Configuration (always configurable)
            // Accepts both shelly_3em_* (classic 3EM) and shelly_pro_3em_* (Pro Gen2/Gen3) keys
            {
                // phase_mode: prefer shelly_pro_3em key if present, fall back to shelly_3em key
                const auto& pmPro = doc["shelly_pro_3em_phase_mode"];
                const auto& pmStd = doc["shelly_3em_phase_mode"];
                int mode = -1;
                if (!pmPro.isNull()) mode = pmPro.as<int>();
                else if (!pmStd.isNull()) mode = pmStd.as<int>();
                if (mode >= 0 && mode <= 4) {
                    g_config.shelly_3em.phase_mode = static_cast<PhaseCalcMode>(mode);
                }
                // diverter_phase
                if (!doc["shelly_pro_3em_diverter_phase"].isNull())
                    g_config.shelly_3em.diverter_phase = doc["shelly_pro_3em_diverter_phase"].as<int>();
                else
                    g_config.shelly_3em.diverter_phase = doc["shelly_3em_diverter_phase"] | g_config.shelly_3em.diverter_phase;
                // diverter_phase_max_w
                if (!doc["shelly_pro_3em_diverter_phase_max_w"].isNull())
                    g_config.shelly_3em.diverter_phase_max_w = doc["shelly_pro_3em_diverter_phase_max_w"].as<int>();
                else
                    g_config.shelly_3em.diverter_phase_max_w = doc["shelly_3em_diverter_phase_max_w"] | g_config.shelly_3em.diverter_phase_max_w;
                // phase_protection_enabled
                if (!doc["shelly_pro_3em_phase_protection"].isNull())
                    g_config.shelly_3em.phase_protection_enabled = doc["shelly_pro_3em_phase_protection"].as<bool>();
                else
                    g_config.shelly_3em.phase_protection_enabled = doc["shelly_3em_phase_protection"] | g_config.shelly_3em.phase_protection_enabled;
            }

            strlcpy(g_config.onofre_han.ip, doc["onofre_han_ip"] | g_config.onofre_han.ip, sizeof(g_config.onofre_han.ip));
            g_config.onofre_han.enabled = doc["onofre_han_enabled"] | g_config.onofre_han.enabled;
            
            // Nova lógica modular de fonte
            if (!doc["source"].isNull()) {
                JsonObject source = doc["source"];
                if (!source["type"].isNull()) {
                    const char* newType = source["type"];
                    // modbus_universal always configurable
                    strlcpy(g_config.source.type, newType, sizeof(g_config.source.type));
                }
                if (!source["profile_id"].isNull()) strlcpy(g_config.source.profile_id, source["profile_id"], sizeof(g_config.source.profile_id));
                if (!source["ip"].isNull()) strlcpy(g_config.source.ip, source["ip"], sizeof(g_config.source.ip));
                g_config.source.port = source["port"] | g_config.source.port;
                g_config.source.modbus_id = source["modbus_id"] | g_config.source.modbus_id;
                g_config.source.grid_reg = source["grid_reg"] | g_config.source.grid_reg;
                g_config.source.pv_reg = source["pv_reg"] | g_config.source.pv_reg;
                g_config.source.soc_reg = source["soc_reg"] | g_config.source.soc_reg;
                g_config.source.batt_power_reg = source["batt_power_reg"] | g_config.source.batt_power_reg;
                if (!source["phase_count"].isNull()) g_config.source.phase_count = source["phase_count"].as<uint8_t>();
                g_config.source.grid_reg_l2 = source["grid_reg_l2"] | g_config.source.grid_reg_l2;
                g_config.source.grid_reg_l3 = source["grid_reg_l3"] | g_config.source.grid_reg_l3;
                g_config.source.load_reg = source["load_reg"] | g_config.source.load_reg;
                g_config.source.load_reg_l2 = source["load_reg_l2"] | g_config.source.load_reg_l2;
                g_config.source.load_reg_l3 = source["load_reg_l3"] | g_config.source.load_reg_l3;
                g_config.source.scale_factor = source["scale_factor"] | g_config.source.scale_factor;
                if (!source["username"].isNull()) strlcpy(g_config.source.username, source["username"], sizeof(g_config.source.username));
                if (!source["password"].isNull()) {
                    const char* pw = source["password"];
                    // Only update if not masked placeholder
                    if (strcmp(pw, "********") != 0) {
                        strlcpy(g_config.source.password, pw, sizeof(g_config.source.password));
                    }
                }
                g_config.source.is_rtu_over_tcp = source["is_rtu_over_tcp"] | g_config.source.is_rtu_over_tcp;
                if (!source["use_input_registers"].isNull()) g_config.source.use_input_registers = source["use_input_registers"].as<bool>();
                if (!source["use_32bit_registers"].isNull()) g_config.source.use_32bit_registers = source["use_32bit_registers"].as<bool>();
                if (!source["swap_words"].isNull()) g_config.source.swap_words = source["swap_words"].as<bool>();
                if (!source["soc_scale_10"].isNull()) g_config.source.soc_scale_10 = source["soc_scale_10"].as<bool>();
                if (!source["use_solarman_v5"].isNull()) g_config.source.use_solarman_v5 = source["use_solarman_v5"].as<bool>();
                if (!source["logger_sn"].isNull()) g_config.source.logger_sn = source["logger_sn"].as<uint32_t>();
                if (!source["sems_plant_id"].isNull()) strlcpy(g_config.source.sems_plant_id, source["sems_plant_id"], sizeof(g_config.source.sems_plant_id));
                g_config.source.rx_pin = source["rx_pin"] | g_config.source.rx_pin;
                g_config.source.tx_pin = source["tx_pin"] | g_config.source.tx_pin;
                g_config.source.de_pin = source["de_pin"] | g_config.source.de_pin;
                // MQTT Source topics
                if (!source["mqtt_broker"].isNull()) strlcpy(g_config.source.mqtt_broker, source["mqtt_broker"], sizeof(g_config.source.mqtt_broker));
                g_config.source.mqtt_port = source["mqtt_port"] | g_config.source.mqtt_port;
                if (!source["mqtt_topic_grid"].isNull()) strlcpy(g_config.source.mqtt_topic_grid, source["mqtt_topic_grid"], sizeof(g_config.source.mqtt_topic_grid));
                if (!source["mqtt_topic_solar"].isNull()) strlcpy(g_config.source.mqtt_topic_solar, source["mqtt_topic_solar"], sizeof(g_config.source.mqtt_topic_solar));
                if (!source["mqtt_topic_battery"].isNull()) strlcpy(g_config.source.mqtt_topic_battery, source["mqtt_topic_battery"], sizeof(g_config.source.mqtt_topic_battery));
                if (!source["mqtt_topic_soc"].isNull()) strlcpy(g_config.source.mqtt_topic_soc, source["mqtt_topic_soc"], sizeof(g_config.source.mqtt_topic_soc));
                if (!source["mqtt_user"].isNull()) strlcpy(g_config.source.mqtt_user, source["mqtt_user"], sizeof(g_config.source.mqtt_user));
                if (!source["mqtt_pass"].isNull()) {
                    const char* pw = source["mqtt_pass"];
                    if (strcmp(pw, "********") != 0) {
                        strlcpy(g_config.source.mqtt_pass, pw, sizeof(g_config.source.mqtt_pass));
                    }
                }
                if (!source["invert_battery_sign"].isNull()) g_config.source.invert_battery_sign = source["invert_battery_sign"].as<bool>();
            }
            
            // Secondary PV sources (PRO)
            if (!doc["source_pv1_enabled"].isNull()) g_config.source_pv1_enabled = doc["source_pv1_enabled"].as<bool>();
            if (!doc["source_pv2_enabled"].isNull()) g_config.source_pv2_enabled = doc["source_pv2_enabled"].as<bool>();
            {
                EnergySourceConfig* pv_cfg[2] = { &g_config.source_pv1, &g_config.source_pv2 };
                const char* keys[2] = { "source_pv1", "source_pv2" };
                for (int i = 0; i < 2; i++) {
                    if (doc[keys[i]].is<JsonObject>()) {
                        // Preserve passwords if masked placeholder is sent
                        char prev_pw[64], prev_mqtt_pw[64];
                        strlcpy(prev_pw, pv_cfg[i]->password, sizeof(prev_pw));
                        strlcpy(prev_mqtt_pw, pv_cfg[i]->mqtt_pass, sizeof(prev_mqtt_pw));
                        ConfigManager::loadSourceFromJson(doc[keys[i]].as<JsonObject>(), *pv_cfg[i]);
                        if (strcmp(pv_cfg[i]->password, "********") == 0) {
                            strlcpy(pv_cfg[i]->password, prev_pw, sizeof(pv_cfg[i]->password));
                        }
                        if (strcmp(pv_cfg[i]->mqtt_pass, "********") == 0) {
                            strlcpy(pv_cfg[i]->mqtt_pass, prev_mqtt_pw, sizeof(pv_cfg[i]->mqtt_pass));
                        }
                    }
                }
            }

            // AC-coupled battery source (PRO)
            if (!doc["source_battery_enabled"].isNull())
                g_config.source_battery_enabled = doc["source_battery_enabled"].as<bool>();
            if (doc["source_battery"].is<JsonObject>()) {
                ConfigManager::loadSourceFromJson(doc["source_battery"].as<JsonObject>(), g_config.source_battery);
            }

            // Load Meter (PRO)
            if (!doc["load_meter_enabled"].isNull())
                g_config.load_meter_enabled = doc["load_meter_enabled"].as<bool>();
            if (!doc["load_meter_ip"].isNull())
                strlcpy(g_config.load_meter_ip, doc["load_meter_ip"] | "", sizeof(g_config.load_meter_ip));
            if (!doc["load_meter_username"].isNull())
                strlcpy(g_config.load_meter_username, doc["load_meter_username"] | "", sizeof(g_config.load_meter_username));
            if (!doc["load_meter_password"].isNull() &&
                strcmp(doc["load_meter_password"] | "", "********") != 0)
                strlcpy(g_config.load_meter_password, doc["load_meter_password"], sizeof(g_config.load_meter_password));
            
            // Also handle top-level profile_id (from JS form)
            if (!doc["profile_id"].isNull()) {
                strlcpy(g_config.source.profile_id, doc["profile_id"], sizeof(g_config.source.profile_id));
            }

            // MQTT main config (top-level) - accept both naming conventions
            if (!doc["mqtt_broker"].isNull()) strlcpy(g_config.mqtt.broker, doc["mqtt_broker"], sizeof(g_config.mqtt.broker));
            else if (!doc["broker"].isNull()) strlcpy(g_config.mqtt.broker, doc["broker"], sizeof(g_config.mqtt.broker));
            if (!doc["mqtt_port"].isNull()) g_config.mqtt.port = doc["mqtt_port"].as<uint16_t>();
            else if (!doc["port"].isNull()) g_config.mqtt.port = doc["port"].as<uint16_t>();
            if (!doc["mqtt_username"].isNull()) strlcpy(g_config.mqtt.username, doc["mqtt_username"], sizeof(g_config.mqtt.username));
            else if (!doc["username"].isNull()) strlcpy(g_config.mqtt.username, doc["username"], sizeof(g_config.mqtt.username));
            if (!doc["mqtt_password"].isNull()) {
                const char* pw = doc["mqtt_password"];
                if (strcmp(pw, "********") != 0) {
                    strlcpy(g_config.mqtt.password, pw, sizeof(g_config.mqtt.password));
                }
            } else if (!doc["password"].isNull()) {
                const char* pw = doc["password"];
                if (strcmp(pw, "********") != 0) {
                    strlcpy(g_config.mqtt.password, pw, sizeof(g_config.mqtt.password));
                }
            }
            if (!doc["mqtt_enabled"].isNull()) g_config.mqtt.enabled = doc["mqtt_enabled"].as<bool>();
            else if (!doc["enabled"].isNull()) g_config.mqtt.enabled = doc["enabled"].as<bool>();

            // Ensure MQTT config is saved to top-level config.json
            // This guarantees persistence after reboot
            // (fields already copied to g_config.mqtt above)
            
            // Modbus logic (legacy)
            g_config.inversor.baud_rate = doc["modbus_baud"] | g_config.inversor.baud_rate;
            strlcpy(g_config.inversor.tcp_ip, doc["modbus_tcp_ip"] | g_config.inversor.tcp_ip, sizeof(g_config.inversor.tcp_ip));
            g_config.inversor.tcp_port = doc["modbus_tcp_port"] | g_config.inversor.tcp_port;

            if (!doc["data_source"].isNull()) {
                int ds = doc["data_source"].as<int>();
                if (ds >= 0 && ds <= 5) g_config.data_source = static_cast<DataSourceType>(ds);
            }
            
            if (!doc["excess_power_threshold_w"].isNull()) g_config.excess_power_threshold_w = doc["excess_power_threshold_w"].as<float>();
            if (!doc["hysteresis_w"].isNull()) g_config.hysteresis_w = doc["hysteresis_w"].as<float>();
            if (!doc["min_battery_soc"].isNull()) g_config.min_battery_soc = doc["min_battery_soc"].as<float>();
            if (!doc["battery_priority_mode"].isNull()) g_config.battery_priority_mode = doc["battery_priority_mode"].as<bool>();
            if (!doc["battery_discharge_threshold_w"].isNull()) g_config.battery_discharge_threshold_w = doc["battery_discharge_threshold_w"].as<float>();
            if (!doc["thermostat_detect_enabled"].isNull()) g_config.thermostat_detect_enabled = doc["thermostat_detect_enabled"].as<bool>();
            if (!doc["thermostat_grid_export_w"].isNull()) g_config.thermostat_grid_export_w = doc["thermostat_grid_export_w"].as<float>();
            if (!doc["thermostat_soc_max"].isNull()) g_config.thermostat_soc_max = doc["thermostat_soc_max"].as<float>();
            if (!doc["thermostat_pwm_min_pct"].isNull()) g_config.thermostat_pwm_min_pct = doc["thermostat_pwm_min_pct"].as<float>();
            
            if (!doc["pwm_mode"].isNull()) {
                int pm = doc["pwm_mode"].as<int>();
                if (pm >= 0 && pm <= 2) {
                    g_config.pwm.mode = static_cast<LoadMode>(pm);
                    // Update system state immediately for instant UI feedback
                    g_system_state.pwm_mode = g_config.pwm.mode;
                    
                    // SYNC: Mirror main mode to Channel 1 (Channel 1 is the legacy/primary channel)
                    if (g_config.pwm.channels[0].enabled) {
                        g_config.pwm.channels[0].mode = g_config.pwm.mode;
                        // If entering MANUAL mode, sync manual_duty too
                        if (g_config.pwm.mode == LoadMode::MANUAL) {
                            g_config.pwm.channels[0].manual_duty = g_config.pwm.manual_duty;
                        }
                    }
                }
            }
            if (!doc["pwm_manual_duty"].isNull()) {
                g_config.pwm.manual_duty = doc["pwm_manual_duty"].as<int>();
                // SYNC: If Channel 1 is in MANUAL mode, update its manual_duty too
                if (g_config.pwm.channels[0].enabled && g_config.pwm.channels[0].mode == LoadMode::MANUAL) {
                    g_config.pwm.channels[0].manual_duty = g_config.pwm.manual_duty;
                }
            }
            if (!doc["pwm_max_duty"].isNull()) g_config.pwm.max_duty = doc["pwm_max_duty"].as<int>();
            if (!doc["pwm_rated_load_w"].isNull()) {
                float old_global = g_config.pwm.rated_load_w;
                float new_global = doc["pwm_rated_load_w"].as<float>();
                g_config.pwm.rated_load_w = new_global;
                // Sync to channels not individually configured (only when pwm_channels not in this request)
                if (doc["pwm_channels"].isNull()) {
                    for (int _i = 0; _i < 4; _i++) {
                        if (fabsf(g_config.pwm.channels[_i].rated_load_w - old_global) < 1.0f) {
                            g_config.pwm.channels[_i].rated_load_w = new_global;
                        }
                    }
                }
            }
            if (!doc["max_import_power_w"].isNull()) g_config.pwm.max_grid_power_w = doc["max_import_power_w"].as<float>();
            if (!doc["pwm_frequency"].isNull()) {
                float freq = doc["pwm_frequency"].as<float>();
                if (freq > 0) {
                    g_config.pwm.frequency = freq;
                    extern SystemCore system_core;
                    system_core.getPWMDriver().setFrequency(freq);
                }
            }
            if (!doc["pwm_phase_shift"].isNull()) g_config.pwm.phase_shift_enabled = doc["pwm_phase_shift"].as<bool>();
            if (!doc["pwm_cascade_enabled"].isNull()) g_config.pwm.cascade_enabled = doc["pwm_cascade_enabled"].as<bool>();
            
            // PWM Multi-channel configuration
            if (!doc["pwm_channels"].isNull()) {
                JsonArray channels = doc["pwm_channels"];
                extern SystemCore system_core;
                // All 4 PWM channels configurable regardless of PRO
                size_t maxCh = 4;
                for (size_t i = 0; i < channels.size() && i < maxCh; i++) {
                    JsonObject ch = channels[i];
                    int idx = ch["channel"] | (int)i;
                    if (idx >= 0 && idx < 4) {
                        if (!ch["enabled"].isNull()) g_config.pwm.channels[idx].enabled = ch["enabled"].as<bool>();
                        if (!ch["name"].isNull()) {
                            // v2.0: sanitizar nomes de canal (renderizados na UI)
                            char tmp[32];
                            strlcpy(tmp, ch["name"], sizeof(tmp));
                            sanitizeString(tmp, sizeof(tmp));
                            strlcpy(g_config.pwm.channels[idx].name, tmp, sizeof(g_config.pwm.channels[idx].name));
                        }
                        if (!ch["frequency"].isNull()) {
                            float freq = ch["frequency"].as<float>();
                            if (freq > 0) {
                                g_config.pwm.channels[idx].frequency = freq;
                                system_core.getPWMDriver().setFrequency(idx, freq);
                            }
                        }
                        if (!ch["mode"].isNull()) {
                            int m = ch["mode"].as<int>();
                            if (m >= 0 && m <= 3) {
                                LoadMode newMode = static_cast<LoadMode>(m);
                                // Save prev mode before entering BOOST (for restore on expiry)
                                if (newMode == LoadMode::BOOST && g_config.pwm.channels[idx].mode != LoadMode::BOOST) {
                                    g_system_state.ch_boost_prev_mode[idx] = g_config.pwm.channels[idx].mode;
                                    g_system_state.ch_boost_started_ms[idx] = 0; // reset timer so it starts fresh
                                }
                                g_config.pwm.channels[idx].mode = newMode;
                            }
                        }
                        // v1.4.0: ch_mode overrides legacy "mode" key (UI sends ch_mode)
                        if (!ch["ch_mode"].isNull()) {
                            int m = ch["ch_mode"].as<int>();
                            if (m >= 0 && m <= 3) {
                                LoadMode newMode = static_cast<LoadMode>(m);
                                if (newMode == LoadMode::BOOST && g_config.pwm.channels[idx].mode != LoadMode::BOOST) {
                                    g_system_state.ch_boost_prev_mode[idx] = g_config.pwm.channels[idx].mode;
                                    g_system_state.ch_boost_started_ms[idx] = 0;
                                }
                                g_config.pwm.channels[idx].mode = newMode;
                            }
                        }
                        if (!ch["manual_duty"].isNull()) g_config.pwm.channels[idx].manual_duty = ch["manual_duty"].as<uint8_t>();
                        // v1.4.0: ch_manual_duty overrides legacy "manual_duty" key
                        if (!ch["ch_manual_duty"].isNull()) g_config.pwm.channels[idx].manual_duty = ch["ch_manual_duty"].as<uint8_t>();
                        if (!ch["max_duty"].isNull()) g_config.pwm.channels[idx].max_duty = ch["max_duty"].as<uint8_t>();
                        if (!ch["min_duty"].isNull()) g_config.pwm.channels[idx].min_duty = ch["min_duty"].as<uint8_t>();
                        if (!ch["rated_load_w"].isNull()) g_config.pwm.channels[idx].rated_load_w = ch["rated_load_w"].as<float>();
                        if (!ch["ramp_time_ms"].isNull()) g_config.pwm.channels[idx].ramp_time_ms = ch["ramp_time_ms"].as<uint32_t>();
                        if (!ch["order"].isNull()) {
                            int o = ch["order"].as<int>();
                            if (o >= 1 && o <= 4) g_config.pwm.channels[idx].order = (uint8_t)o;
                        }
                        if (!ch["spillover_on_pct"].isNull()) {
                            int v = ch["spillover_on_pct"].as<int>();
                            if (v >= 10 && v <= 100) g_config.pwm.channels[idx].spillover_on_pct = (uint8_t)v;
                        }
                        if (!ch["spillover_off_pct"].isNull()) {
                            int v = ch["spillover_off_pct"].as<int>();
                            if (v >= 0 && v < g_config.pwm.channels[idx].spillover_on_pct) g_config.pwm.channels[idx].spillover_off_pct = (uint8_t)v;
                        }
                        // v1.4.0: per-channel AUTO threshold and BOOST timer
                        if (!ch["auto_start_ch"].isNull()) {
                            int v = ch["auto_start_ch"].as<int>();
                            if (v >= 0 && v <= 3) g_config.pwm.channels[idx].auto_start_ch = (uint8_t)v;
                        }
                        if (!ch["auto_start_pct"].isNull()) {
                            int v = ch["auto_start_pct"].as<int>();
                            if (v >= 0 && v <= 100) g_config.pwm.channels[idx].auto_start_pct = (uint8_t)v;
                        }
                        if (!ch["boost_duration_min"].isNull()) {
                            g_config.pwm.channels[idx].boost_duration_min = ch["boost_duration_min"].as<uint16_t>();
                        }
                        if (!ch["boost_duty"].isNull()) {
                            g_config.pwm.channels[idx].boost_duty = ch["boost_duty"].as<uint8_t>();
                        }
                        // v1.3.0 per-channel temperature control
                        if (ch["temp_sensor_role"].is<const char*>()) strlcpy(g_config.pwm.channels[idx].temp_sensor_role, ch["temp_sensor_role"] | "", sizeof(g_config.pwm.channels[idx].temp_sensor_role));
                        if (!ch["temp_min_enabled"].isNull()) g_config.pwm.channels[idx].temp_min_enabled = ch["temp_min_enabled"].as<bool>();
                        if (!ch["temp_min_C"].isNull()) g_config.pwm.channels[idx].temp_min_C = ch["temp_min_C"].as<float>();
                        if (!ch["temp_min_duty"].isNull()) g_config.pwm.channels[idx].temp_min_duty = ch["temp_min_duty"].as<uint8_t>();
                        if (!ch["temp_max_enabled"].isNull()) g_config.pwm.channels[idx].temp_max_enabled = ch["temp_max_enabled"].as<bool>();
                        if (!ch["temp_max_C"].isNull()) g_config.pwm.channels[idx].temp_max_C = ch["temp_max_C"].as<float>();
                        if (!ch["temp_hysteresis_C"].isNull()) g_config.pwm.channels[idx].temp_hysteresis_C = ch["temp_hysteresis_C"].as<float>();
                        // v1.3.0 banda AUTO/MANUAL
                        if (!ch["auto_band_enabled"].isNull())   g_config.pwm.channels[idx].auto_band_enabled   = ch["auto_band_enabled"].as<bool>();
                        if (!ch["auto_band_min_C"].isNull())     g_config.pwm.channels[idx].auto_band_min_C     = ch["auto_band_min_C"].as<float>();
                        if (!ch["auto_band_max_C"].isNull())     g_config.pwm.channels[idx].auto_band_max_C     = ch["auto_band_max_C"].as<float>();
                        if (!ch["manual_band_enabled"].isNull()) g_config.pwm.channels[idx].manual_band_enabled = ch["manual_band_enabled"].as<bool>();
                        if (!ch["manual_band_min_C"].isNull())   g_config.pwm.channels[idx].manual_band_min_C   = ch["manual_band_min_C"].as<float>();
                        if (!ch["manual_band_max_C"].isNull())   g_config.pwm.channels[idx].manual_band_max_C   = ch["manual_band_max_C"].as<float>();
                    }
                }
            }
            
            if (!doc["display_timeout_s"].isNull()) g_config.display_timeout_s = doc["display_timeout_s"].as<uint32_t>();

            // Sensor Configuration
            if (!doc["sensors"].isNull()) {
                JsonObject sensors = doc["sensors"];
                // Copy sensor IDs - always update if present in JSON (even if empty string)
                if (sensors.containsKey("water_id")) strlcpy(g_config.sensors.water_id, sensors["water_id"] | "", sizeof(g_config.sensors.water_id));
                if (sensors.containsKey("triac_id")) strlcpy(g_config.sensors.triac_id, sensors["triac_id"] | "", sizeof(g_config.sensors.triac_id));
                if (sensors.containsKey("env_id")) strlcpy(g_config.sensors.env_id, sensors["env_id"] | "", sizeof(g_config.sensors.env_id));
                if (sensors.containsKey("env_name")) { char tmp[32]; strlcpy(tmp, sensors["env_name"] | "", sizeof(tmp)); sanitizeString(tmp, sizeof(tmp)); strlcpy(g_config.sensors.env_name, tmp, sizeof(g_config.sensors.env_name)); }
                if (sensors.containsKey("extra_id")) strlcpy(g_config.sensors.extra_id, sensors["extra_id"] | "", sizeof(g_config.sensors.extra_id));
                if (sensors.containsKey("extra_name")) { char tmp[32]; strlcpy(tmp, sensors["extra_name"] | "", sizeof(tmp)); sanitizeString(tmp, sizeof(tmp)); strlcpy(g_config.sensors.extra_name, tmp, sizeof(g_config.sensors.extra_name)); }
                if (sensors.containsKey("extra2_id")) strlcpy(g_config.sensors.extra2_id, sensors["extra2_id"] | "", sizeof(g_config.sensors.extra2_id));
                if (sensors.containsKey("extra2_name")) { char tmp[32]; strlcpy(tmp, sensors["extra2_name"] | "", sizeof(tmp)); sanitizeString(tmp, sizeof(tmp)); strlcpy(g_config.sensors.extra2_name, tmp, sizeof(g_config.sensors.extra2_name)); }
                if (sensors.containsKey("extra3_id")) strlcpy(g_config.sensors.extra3_id, sensors["extra3_id"] | "", sizeof(g_config.sensors.extra3_id));
                if (sensors.containsKey("extra3_name")) { char tmp[32]; strlcpy(tmp, sensors["extra3_name"] | "", sizeof(tmp)); sanitizeString(tmp, sizeof(tmp)); strlcpy(g_config.sensors.extra3_name, tmp, sizeof(g_config.sensors.extra3_name)); }
                if (sensors.containsKey("extra4_id")) strlcpy(g_config.sensors.extra4_id, sensors["extra4_id"] | "", sizeof(g_config.sensors.extra4_id));
                if (sensors.containsKey("extra4_name")) { char tmp[32]; strlcpy(tmp, sensors["extra4_name"] | "", sizeof(tmp)); sanitizeString(tmp, sizeof(tmp)); strlcpy(g_config.sensors.extra4_name, tmp, sizeof(g_config.sensors.extra4_name)); }
                if (sensors.containsKey("extra5_id")) strlcpy(g_config.sensors.extra5_id, sensors["extra5_id"] | "", sizeof(g_config.sensors.extra5_id));
                if (sensors.containsKey("extra5_name")) { char tmp[32]; strlcpy(tmp, sensors["extra5_name"] | "", sizeof(tmp)); sanitizeString(tmp, sizeof(tmp)); strlcpy(g_config.sensors.extra5_name, tmp, sizeof(g_config.sensors.extra5_name)); }
                if (sensors.containsKey("one_wire_pin")) {
                    uint8_t pin = sensors["one_wire_pin"].as<uint8_t>();
                    if (pin != 2 && pin != 18 && pin != 19 && pin != 23) pin = 2;
                    g_config.sensors.one_wire_pin = pin;
                    extern SystemCore system_core;
                    system_core.getTempSensor().setOneWirePin(pin);
                }
                if (!sensors["triac_max_temp"].isNull()) g_config.sensors.triac_max_temp = sensors["triac_max_temp"].as<float>();
            }

            // Min temp safety settings
            if (!doc["min_temp_enabled"].isNull()) g_config.min_temp_enabled = doc["min_temp_enabled"].as<bool>();
            if (!doc["min_temp_water"].isNull()) g_config.min_temp_water = doc["min_temp_water"].as<float>();
            if (!doc["min_temp_hysteresis"].isNull()) g_config.min_temp_hysteresis = doc["min_temp_hysteresis"].as<float>();
            if (!doc["min_temp_pwm"].isNull()) {
                int pwmPct = doc["min_temp_pwm"].as<int>();
                g_config.min_temp_pwm = (pwmPct * 255) / 100;
            }
            if (!doc["min_temp_override_all"].isNull()) g_config.min_temp_override_all = doc["min_temp_override_all"].as<bool>();

            // Boost global (painel Boost / HA) — persistido para sobreviver a reboot
            if (!doc["boost_duty_pct"].isNull()) {
                int v = doc["boost_duty_pct"].as<int>();
                if (v >= 0 && v <= 100) {
                    g_config.boost_duty_pct = (uint8_t)v;
                    g_system_state.boost_duty_pct = (uint8_t)v;
                    g_system_state.boost_duty = (v * 255) / 100;
                }
            }
            if (!doc["boost_duration_min"].isNull()) {
                int v = doc["boost_duration_min"].as<int>();
                if (v >= 0 && v <= 480) {
                    g_config.boost_duration_min = (uint16_t)v;
                    g_system_state.boost_duration_min = (uint16_t)v;
                }
            }

            // Temperature band control settings
            if (!doc["auto_temp_band_enabled"].isNull()) g_config.auto_temp_band_enabled = doc["auto_temp_band_enabled"].as<bool>();
            if (!doc["auto_temp_min"].isNull()) g_config.auto_temp_min = doc["auto_temp_min"].as<float>();
            if (!doc["auto_temp_max"].isNull()) g_config.auto_temp_max = doc["auto_temp_max"].as<float>();
            if (!doc["manual_temp_band_enabled"].isNull()) g_config.manual_temp_band_enabled = doc["manual_temp_band_enabled"].as<bool>();
            if (!doc["manual_temp_min"].isNull()) g_config.manual_temp_min = doc["manual_temp_min"].as<float>();
            if (!doc["manual_temp_max"].isNull()) g_config.manual_temp_max = doc["manual_temp_max"].as<float>();

            // Tariff config
            if (!doc["tariff"].isNull()) {
                JsonObject t = doc["tariff"];
                if (!t["type"].isNull()) {
                    int tt = t["type"].as<int>();
                    if (tt >= 0 && tt <= 2) g_config.tariff.type = static_cast<TariffType>(tt);
                }
                if (!t["vazio_start_hour"].isNull()) g_config.tariff.vazio_start_hour = t["vazio_start_hour"].as<uint8_t>();
                if (!t["vazio_start_min"].isNull()) g_config.tariff.vazio_start_min = t["vazio_start_min"].as<uint8_t>();
                if (!t["vazio_end_hour"].isNull()) g_config.tariff.vazio_end_hour = t["vazio_end_hour"].as<uint8_t>();
                if (!t["vazio_end_min"].isNull()) g_config.tariff.vazio_end_min = t["vazio_end_min"].as<uint8_t>();
                if (!t["super_vazio_start_hour"].isNull()) g_config.tariff.super_vazio_start_hour = t["super_vazio_start_hour"].as<uint8_t>();
                if (!t["super_vazio_start_min"].isNull()) g_config.tariff.super_vazio_start_min = t["super_vazio_start_min"].as<uint8_t>();
                if (!t["super_vazio_end_hour"].isNull()) g_config.tariff.super_vazio_end_hour = t["super_vazio_end_hour"].as<uint8_t>();
                if (!t["super_vazio_end_min"].isNull()) g_config.tariff.super_vazio_end_min = t["super_vazio_end_min"].as<uint8_t>();
                if (!t["ponta1_start_hour"].isNull()) g_config.tariff.ponta1_start_hour = t["ponta1_start_hour"].as<uint8_t>();
                if (!t["ponta1_start_min"].isNull()) g_config.tariff.ponta1_start_min = t["ponta1_start_min"].as<uint8_t>();
                if (!t["ponta1_end_hour"].isNull()) g_config.tariff.ponta1_end_hour = t["ponta1_end_hour"].as<uint8_t>();
                if (!t["ponta1_end_min"].isNull()) g_config.tariff.ponta1_end_min = t["ponta1_end_min"].as<uint8_t>();
                if (!t["ponta2_start_hour"].isNull()) g_config.tariff.ponta2_start_hour = t["ponta2_start_hour"].as<uint8_t>();
                if (!t["ponta2_start_min"].isNull()) g_config.tariff.ponta2_start_min = t["ponta2_start_min"].as<uint8_t>();
                if (!t["ponta2_end_hour"].isNull()) g_config.tariff.ponta2_end_hour = t["ponta2_end_hour"].as<uint8_t>();
                if (!t["ponta2_end_min"].isNull()) g_config.tariff.ponta2_end_min = t["ponta2_end_min"].as<uint8_t>();
                if (!t["force_heat_vazio"].isNull()) g_config.tariff.force_heat_vazio = t["force_heat_vazio"].as<bool>();
                if (!t["vazio_pwm"].isNull()) g_config.tariff.vazio_pwm = (t["vazio_pwm"].as<int>() * 255) / 100;
                if (!t["vazio_temp_max"].isNull()) g_config.tariff.vazio_temp_max = t["vazio_temp_max"].as<float>();
                if (!t["force_heat_super_vazio"].isNull()) g_config.tariff.force_heat_super_vazio = t["force_heat_super_vazio"].as<bool>();
                if (!t["super_vazio_pwm"].isNull()) g_config.tariff.super_vazio_pwm = (t["super_vazio_pwm"].as<int>() * 255) / 100;
                if (!t["super_vazio_temp_max"].isNull()) g_config.tariff.super_vazio_temp_max = t["super_vazio_temp_max"].as<float>();
                if (!t["limit_ponta"].isNull()) g_config.tariff.limit_ponta = t["limit_ponta"].as<bool>();
                if (!t["ponta_max_pwm"].isNull()) g_config.tariff.ponta_max_pwm = (t["ponta_max_pwm"].as<int>() * 255) / 100;
            }

            Serial.println("[HTTP] About to save config...");
            if (ConfigManager::save(g_config)) {
                Serial.println("[HTTP] Config saved successfully!");
                server_.send(200, "application/json", "{\"status\":\"ok\"}");
                // Decide if we should reboot after saving config.
                bool should_restart = false;
                if (!doc["wifi_ssid"].isNull() || !doc["wifi_pass"].isNull()) {
                    should_restart = true;
                }
                if (!doc["restart_after_save"].isNull() && doc["restart_after_save"].as<bool>()) {
                    should_restart = true;
                }
                if (!doc["restart"].isNull() && doc["restart"].as<bool>()) {
                    should_restart = true;
                }
                if (!should_restart && g_config.mqtt.enabled) {
                    // A task MQTT deteta a mudança de config via hash e religa em
                    // background — nunca bloquear o handler HTTP com connect()
                    extern SystemCore system_core;
                    system_core.getMQTTManager().startTask();
                }
                // Reinitialize energy source if source config changed
                if (!doc["source"].isNull()) {
                    extern SystemCore system_core;
                    system_core.reinitSource();
                }
                if (should_restart) {
                    extern SystemState g_system_state;
                    g_system_state.restart_required = true;
                    g_system_state.restart_request_time = millis();
                }
                return;
            }
        }
    }
    server_.send(400, "application/json", "{\"status\":\"error\"}");
}

void HTTPServer::handleScan() {
    if (wifi_mgr_) {
        server_.send(200, "application/json", wifi_mgr_->getScanResults());
    } else {
        server_.send(500, "application/json", "{\"status\":\"error\"}");
    }
}

void HTTPServer::handleScanSensors() {
    extern SystemCore system_core;
    String json = system_core.rescanSensors();
    server_.send(200, "application/json", json);
}

// Variável global para agendar restart após setup
static unsigned long g_setup_restart_time = 0;

void HTTPServer::handleSetupConfig() {
    extern SystemState g_system_state;
    // v2.0: configuração de WiFi só é aceite em modo SETUP (AP).
    // Em modo normal a Rede/credenciais mudam-se via POST /config autenticado.
    if (g_system_state.mode != OperationMode::SETUP) {
        server_.send(403, "application/json", "{\"status\":\"error\",\"message\":\"Available in SETUP mode only\"}");
        return;
    }
    if (server_.hasArg("plain")) {
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, server_.arg("plain"));
        
        if (!error) {
            // Aceitar tanto 'ssid' como 'wifi_ssid', e 'wifi_pass' como 'password'
            const char* ssid = doc["wifi_ssid"] | doc["ssid"] | "";
            const char* pass = doc["wifi_pass"] | doc["password"] | "";
            
            // Validar SSID não vazio
            if (strlen(ssid) == 0) {
                server_.send(400, "application/json", "{\"status\":\"error\",\"message\":\"SSID is required\"}");
                return;
            }
            
            strlcpy(g_config.wifi.ssid, ssid, sizeof(g_config.wifi.ssid));
            strlcpy(g_config.wifi.password, pass, sizeof(g_config.wifi.password));
            
            Serial.print("[HTTP] WiFi config received - SSID: ");
            Serial.println(ssid);

            // === TESTAR LIGAÇÃO ANTES DE REINICIAR ===
            // Tenta conectar enquanto AP continua activo (15s timeout)
            // Dá feedback imediato ao utilizador: IP obtido ou erro de credenciais
            String obtainedIP = "";
            if (wifi_mgr_) {
                Serial.println("[HTTP] Testing WiFi credentials while AP active...");
                obtainedIP = wifi_mgr_->tryConnectKeepAP(ssid, pass, 20000);
            }

            if (ConfigManager::save(g_config)) {
                Serial.println("[HTTP] Config saved successfully");
                
                // Construir resposta com IP (se obtido) ou sem
                String response = "{\"status\":\"ok\",\"message\":\"Configuration saved. Restarting...\"";
                if (obtainedIP.length() > 0 && obtainedIP != "0.0.0.0") {
                    response += ",\"ip\":\"" + obtainedIP + "\"";
                    Serial.print("[HTTP] WiFi connected! IP: ");
                    Serial.println(obtainedIP);
                } else {
                    // Ligação falhou — avisar mas guardar mesmo assim
                    // (pode ser timeout, sinal fraco, etc. — credenciais podem estar certas)
                    Serial.println("[HTTP] WARNING: WiFi connection test failed/timeout. Config saved anyway.");
                    response += ",\"warning\":\"WiFi connection test timed out. Check SSID/password and signal strength.\"";
                }
                response += "}";
                
                server_.send(200, "application/json", response);
                
                // Agendar restart para daqui a 3 segundos (tempo para resposta ser enviada)
                g_setup_restart_time = millis() + 3000;
                return;
            } else {
                Serial.println("[HTTP] Failed to save config!");
                server_.send(500, "application/json", "{\"status\":\"error\",\"message\":\"Failed to save config\"}");
                return;
            }
        }
    }
    server_.send(400, "application/json", "{\"status\":\"error\",\"message\":\"Invalid request\"}");
}

void HTTPServer::checkPendingRestart() {
    if (g_setup_restart_time > 0 && millis() >= g_setup_restart_time) {
        Serial.println("[HTTP] Restart agendado - a reiniciar...");
        delay(100);
        ESP.restart();
    }
}

void HTTPServer::handleCaptivePortal() {
    // Responder com página HTML que faz redirect via JavaScript
    // Isto evita que o Windows/browsers interpretem o redirect para a URL original da Microsoft
    String html = R"(<!DOCTYPE html>
<html><head>
<meta charset='utf-8'>
<meta http-equiv='refresh' content='0; url=http://192.168.4.1/'>
<script>window.location.href='http://192.168.4.1/';</script>
</head><body>
<p>A redirecionar para <a href='http://192.168.4.1/'>SolarDiverter Setup</a>...</p>
</body></html>)";
    server_.send(200, "text/html", html);
}

void HTTPServer::handleNotFound() {
    extern SystemState g_system_state;
    String uri = server_.uri();
    // Logar todos os pedidos não encontrados
    LOGE("HTTP", "404 Not Found: %s (Host: %s)", uri.length() > 0 ? uri.c_str() : "empty", server_.hostHeader().c_str());
    // Whitelist de ficheiros/endpoints necessários para o setup
    if (g_system_state.mode == OperationMode::SETUP) {
        if (uri == "/setup.html" || uri == "/style.css" || uri == "/script.js" || 
            uri == "/scan" || uri == "/setup_config" || uri == "/favicon.ico") {
            server_.send(404, "text/plain", "Not Found");
            return;
        }
        handleCaptivePortal();
        return;
    }
    // Nunca provocar crash, devolver sempre 404
    server_.send(404, "text/plain", "Not found");
}

void HTTPServer::handleLogs() {
    server_.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
    server_.sendHeader("Pragma", "no-cache");
    server_.sendHeader("Expires", "-1");
    server_.send(200, "text/plain", g_log_buffer.getLogs());
}
