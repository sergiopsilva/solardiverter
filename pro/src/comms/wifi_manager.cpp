#include "comms/wifi_manager.h"

// v2.0: password WPA2 do AP de setup (universal documentada — ver SECURITY.md)
#define SETUP_AP_PASSWORD "solardiverter"
#include "logger.h"
#include "system_state.h"

extern SystemState g_system_state;

#define TAG "WIFI"

void WiFiManager::init(const WiFiConfig& config) {
    config_ = config;
    
    // Modo STA
    WiFi.mode(WIFI_STA);
    WiFi.setHostname("solardiverter");
    LOGI(TAG, "Initialization complete");
}

void WiFiManager::startAP(const char* ssid) {
    // Garantir que não há estado antigo que cause resets/reconexões
    WiFi.softAPdisconnect(true);
    WiFi.disconnect(true, true);
    WiFi.setAutoConnect(false);
    WiFi.setAutoReconnect(false);
    WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(false); // Evitar quedas do AP por power-save
    
    IPAddress apIP(192, 168, 4, 1);
    IPAddress subnet(255, 255, 255, 0);
    WiFi.softAPConfig(apIP, apIP, subnet);
    
    // v2.0: AP de setup protegido com WPA2 (password por omissão, documentada no
    // manual e SECURITY.md; pode ser personalizada futuramente via config)
    WiFi.softAP(ssid, SETUP_AP_PASSWORD);
    
    // Pequeno delay para garantir que o AP está pronto
    delay(100);
    
    // Captive Portal DNS Server
    dns_server_.start(53, "*", apIP);
    ap_active_ = true;
    
    LOGI(TAG, "AP started: %s (IP: %s)", ssid, WiFi.softAPIP().toString().c_str());
    LOGI(TAG, "AP password: %s", SETUP_AP_PASSWORD);

    // Pré-iniciar scan WiFi em background: o 1º scan após ligar o AP costuma
    // falhar no ESP32 (rádio a estabilizar). Com o retry automático em
    // getScanResults() a lista fica pronta quando a página de setup pedir /scan
    // — evita o dropdown de redes vazio no primeiro acesso.
    startAsyncScan();
}

bool WiFiManager::connect(const char* ssid, const char* password, uint32_t timeout_ms) {
    ap_active_ = false;
    dns_server_.stop();
    connecting_ = true;
    
    // Reset WiFi suave - não apagar credenciais nem desligar rádio agressivamente
    WiFi.disconnect(false);  // false = manter rádio ligado
    delay(100);
    
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);  // Desativar power save - evita desconexões
    delay(500);  // Dar tempo ao rádio para estabilizar em modo STA
    
    if (!config_.dhcp) {
        IPAddress local_ip, gateway, subnet, dns1, dns2;
        local_ip.fromString(config_.static_ip);
        gateway.fromString(config_.gateway);
        subnet.fromString(config_.subnet);
        dns1.fromString(config_.dns1);
        dns2.fromString(config_.dns2);
        
        if (!WiFi.config(local_ip, gateway, subnet, dns1, dns2)) {
            LOGE(TAG, "STA Failed to configure Static IP");
        } else {
            LOGI(TAG, "STA Static IP Configured");
        }
    }

    WiFi.setAutoReconnect(true);  // Auto-reconnect nativo do ESP32
    
    LOGI(TAG, "Connecting to %s...", ssid);
    WiFi.begin(ssid, password);

    uint32_t start = millis();
    uint32_t last_log_time = 0;
    
    while ((millis() - start) < timeout_ms) {
        wl_status_t status = WiFi.status();
        
        if (status == WL_CONNECTED) {
            LOGI(TAG, "Connected! IP: %s", WiFi.localIP().toString().c_str());
            connecting_ = false;
            return true;
        }
        
        // Log progress every 2 seconds
        if (millis() - last_log_time > 2000) {
            LOGI(TAG, "Connecting... Status: %d", status);
            last_log_time = millis();
        }
        
        delay(100);
    }
    
    LOGE(TAG, "Connection timeout after %lu ms. Status: %d", timeout_ms, WiFi.status());
    connecting_ = false;
    return false;
}

String WiFiManager::tryConnectKeepAP(const char* ssid, const char* password, uint32_t timeout_ms) {
    // Mantém o AP ativo enquanto tenta conectar em modo STA
    // Útil para setup - obter IP antes de reiniciar
    
    LOGI(TAG, "Trying to connect to %s while keeping AP active...", ssid);
    
    // Mudar para modo AP+STA (mantém AP)
    WiFi.mode(WIFI_AP_STA);
    delay(100);
    
    // Tentar conectar
    WiFi.begin(ssid, password);
    
    uint32_t start = millis();
    while ((millis() - start) < timeout_ms) {
        if (WiFi.status() == WL_CONNECTED) {
            String ip = WiFi.localIP().toString();
            LOGI(TAG, "Connected! IP: %s (AP still active)", ip.c_str());
            return ip;
        }
        
        // Continuar a processar DNS do AP enquanto espera
        if (ap_active_) {
            dns_server_.processNextRequest();
        }
        
        delay(100);
    }
    
    LOGW(TAG, "Connection attempt failed (timeout). AP still active.");
    // Desconectar STA mas manter AP
    WiFi.disconnect(false);
    return "";
}

void WiFiManager::update() {
    if (ap_active_) {
        dns_server_.processNextRequest();
        return;
    }
    
    // Não interferir se está a conectar ativamente
    if (connecting_) {
        return;
    }
    
    // WiFi reconnection check - deixar o AutoReconnect nativo trabalhar primeiro
    // Só intervir se realmente desconectado por muito tempo
    static uint32_t last_wifi_check = 0;
    static uint32_t disconnect_start = 0;
    static uint8_t reconnect_attempts = 0;
    static bool using_backup = false;
    uint32_t now = millis();
    
    // Verificar a cada 10 segundos
    if (now - last_wifi_check >= 10000) {
        last_wifi_check = now;
        
        if (WiFi.status() != WL_CONNECTED) {
            if (disconnect_start == 0) {
                disconnect_start = now;
                LOGW(TAG, "WiFi disconnected. AutoReconnect should handle it...");
            }
            
            // Só intervir manualmente após 30 segundos de desconexão
            // (dar tempo ao AutoReconnect nativo do ESP32)
            uint32_t disconnected_time = now - disconnect_start;
            
            if (disconnected_time > 30000) {
                reconnect_attempts++;
                
                // Alternar entre rede primária e backup (se configurada)
                const char* try_ssid = config_.ssid;
                const char* try_pass = config_.password;
                
                if (reconnect_attempts > 2 && strlen(config_.ssid_backup) > 0) {
                    using_backup = !using_backup;
                    if (using_backup) {
                        try_ssid = config_.ssid_backup;
                        try_pass = config_.password_backup;
                    }
                }
                
                LOGW(TAG, "WiFi still disconnected after %lus. Trying '%s' (attempt %d)...", 
                     disconnected_time / 1000, try_ssid, reconnect_attempts);
                
                // Tentar reconectar sem reset agressivo
                WiFi.disconnect(false);  // false = manter radio ligado
                delay(100);
                WiFi.begin(try_ssid, try_pass);
                
                // Reset o timer para dar mais 60s ao próximo check
                disconnect_start = now;
                
                // Após 10 tentativas manuais (~10 min), entrar em AP recovery
                if (reconnect_attempts >= 10) {
                    LOGE(TAG, "WiFi failed after %d manual attempts. Starting AP fallback...", reconnect_attempts);
                    startAP("SolarDiverter-Recovery");
                    extern SystemState g_system_state;
                    g_system_state.mode = OperationMode::SETUP;
                    reconnect_attempts = 0;
                    disconnect_start = 0;
                    using_backup = false;
                }
            }
        } else {
            // Conectado - reset contadores
            if (disconnect_start > 0) {
                LOGI(TAG, "WiFi reconnected after %lus", (now - disconnect_start) / 1000);
            }
            disconnect_start = 0;
            reconnect_attempts = 0;
            using_backup = false;
        }
    }
}

void WiFiManager::disconnect() {
    WiFi.disconnect(true);  // true = desativar a rádio
}

void WiFiManager::startAsyncScan() {
    if (scan_in_progress_) return; // Já está a fazer scan
    
    LOGI(TAG, "Starting async WiFi scan...");
    WiFi.scanDelete();
    WiFi.scanNetworks(true); // async=true, não bloqueia
    scan_in_progress_ = true;
}

String WiFiManager::getScanResults() {
    if (!scan_in_progress_) {
        // Nenhum scan em curso, iniciar um novo
        startAsyncScan();
        return "{\"status\":\"scanning\"}";
    }
    
    int n = WiFi.scanComplete();
    
    if (n == WIFI_SCAN_RUNNING) {
        return "{\"status\":\"scanning\"}";
    }
    
    scan_in_progress_ = false;
    
    if (n < 0 || n == 0) {
        // O 1º scan após o arranque do AP falha ou vem vazio com frequência
        // (rádio ainda a estabilizar). Retentar até 3x — o JS faz polling a
        // cada 1.5s, servindo de atraso natural entre tentativas.
        WiFi.scanDelete();
        if (scan_retry_count_ < 3) {
            scan_retry_count_++;
            LOGW(TAG, "Scan %s (n=%d). Retry %d/3...",
                 n < 0 ? "failed" : "empty", n, scan_retry_count_);
            startAsyncScan();
            return "{\"status\":\"scanning\"}";
        }
        scan_retry_count_ = 0;
        if (n < 0) {
            LOGE(TAG, "Async WiFi scan failed after 3 retries: %d", n);
            return "{\"status\":\"error\"}";
        }
        LOGW(TAG, "Scan returned 0 networks after 3 retries");
        return "{\"status\":\"done\",\"networks\":[]}";
    }
    
    scan_retry_count_ = 0;
    
    LOGI(TAG, "Async scan complete. Found %d networks", n);
    String json = "{\"status\":\"done\",\"networks\":[";
    for (int i = 0; i < n; ++i) {
        if (i > 0) json += ",";
        // Escapar aspas no SSID
        String ssid = WiFi.SSID(i);
        ssid.replace("\"", "\\\"");
        int ch = WiFi.channel(i);
        // Canal 1-13 = 2.4GHz; 36+ = 5GHz
        bool is5g = (ch >= 36);
        json += "{\"ssid\":\"" + ssid + "\",";
        json += "\"rssi\":" + String(WiFi.RSSI(i)) + ",";
        json += "\"enc\":" + String(WiFi.encryptionType(i)) + ",";
        json += "\"ch\":" + String(ch) + ",";
        json += "\"band\":\"" + String(is5g ? "5GHz" : "2.4GHz") + "\"}";
    }
    json += "]}";
    WiFi.scanDelete();
    cached_scan_results_ = json;
    return json;
}

String WiFiManager::scanNetworks() {
    // Legado: scan síncrono (mantido para compatibilidade)
    LOGI(TAG, "Starting WiFi scan...");
    WiFi.scanDelete();
    int n = WiFi.scanNetworks(false, false, false, 300); 
    if (n < 0) {
        LOGE(TAG, "WiFi scan failed with error: %d. Trying simple scan...", n);
        n = WiFi.scanNetworks();
    }
    if (n < 0) {
        LOGE(TAG, "All WiFi scan attempts failed");
        return "[]";
    }
    LOGI(TAG, "Scan complete. Found %d networks", n);
    String json = "[";
    for (int i = 0; i < n; ++i) {
        if (i > 0) json += ",";
        // Escapar aspas no SSID para evitar JSON injection
        String ssid = WiFi.SSID(i);
        ssid.replace("\"", "\\\"");
        json += "{\"ssid\":\"" + ssid + "\",";
        json += "\"rssi\":" + String(WiFi.RSSI(i)) + ",";
        json += "\"enc\":" + String(WiFi.encryptionType(i)) + "}";
    }
    json += "]";
    WiFi.scanDelete();
    return json;
}
