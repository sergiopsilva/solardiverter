
#include <FS.h>
#include <SPIFFS.h>
#include <ArduinoJson.h>
#include "nvs_config.h"

void debugPrintConfigFile() {
    // Nota: Esta função deve ser chamada após SPIFFS.begin() em initHardware()
    // Não chamar SPIFFS.begin() aqui para evitar double-init
    if (!SPIFFS.exists("/config.json")) {
        Serial.println("⚠️ /config.json não existe");
        return;
    }
    File f = SPIFFS.open("/config.json", "r");
    if (!f) {
        Serial.println("❌ Falha ao abrir /config.json");
        return;
    }
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) {
        Serial.println("⚠️ config.json ilegível (sem dump)");
        return;
    }
    // v2.0: mascarar segredos antes de imprimir (segurança)
    const char* top_secrets[] = {"wifi_pass", "wifi_pass_backup", "mqtt_password",
                                 "auth_password", "duckdns_token", "load_meter_password"};
    for (const char* k : top_secrets) {
        if (doc[k].is<const char*>()) doc[k] = "********";
    }
    const char* src_keys[] = {"source", "source_pv1", "source_pv2", "source_battery"};
    for (const char* sk : src_keys) {
        if (doc[sk].is<JsonObject>()) {
            if (doc[sk]["password"].is<const char*>()) doc[sk]["password"] = "********";
            if (doc[sk]["mqtt_pass"].is<const char*>()) doc[sk]["mqtt_pass"] = "********";
        }
    }
    Serial.println("📄 Conteúdo de /config.json (segredos mascarados):");
    String out;
    serializeJsonPretty(doc, out);
    Serial.println(out);
}
#include "core/system_core.h"
#include <SPIFFS.h>
#include <ESPmDNS.h>
#include <NetBIOS.h>
#include <WiFi.h>
extern "C" {
    #include "esp_netif.h"
}
#include "config_manager.h"
#include "logger.h"
#include "models/source_factory.h"
#include "core/pro_activation.h"
#include "core/energy_history.h"
#include "core/tariff_helper.h"

#define TAG "CORE"

// Estado global
SystemState g_system_state;
SystemConfig g_config;

// Forward declaration para callback MQTT
void handleMQTTCommand(const char* command, const char* payload);

void SystemCore::begin() {
    // Iniciar comunicação serial (debug)
    Serial.begin(115200);
    delay(1000);
    LOGI(TAG, "SolarDiverter starting...");

    // Log da causa do último reset — essencial para diagnosticar reboots inesperados
    {
        esp_reset_reason_t reason = esp_reset_reason();
        const char* reason_str = "UNKNOWN";
        switch (reason) {
            case ESP_RST_POWERON:   reason_str = "POWER_ON"; break;
            case ESP_RST_EXT:       reason_str = "EXT_PIN"; break;
            case ESP_RST_SW:        reason_str = "SOFTWARE (ESP.restart())"; break;
            case ESP_RST_PANIC:     reason_str = "PANIC/CRASH (exception)"; break;
            case ESP_RST_INT_WDT:   reason_str = "INTERRUPT_WATCHDOG"; break;
            case ESP_RST_TASK_WDT:  reason_str = "TASK_WATCHDOG"; break;
            case ESP_RST_WDT:       reason_str = "OTHER_WATCHDOG"; break;
            case ESP_RST_DEEPSLEEP: reason_str = "DEEP_SLEEP_WAKEUP"; break;
            case ESP_RST_BROWNOUT:  reason_str = "BROWNOUT (low voltage!)"; break;
            case ESP_RST_SDIO:      reason_str = "SDIO"; break;
            default: break;
        }
        LOGI(TAG, "*** RESET REASON: %s (code %d) ***", reason_str, (int)reason);
        Serial.printf("[BOOT] Reset reason: %s\n", reason_str);
        strlcpy(g_system_state.last_reset_reason, reason_str, sizeof(g_system_state.last_reset_reason));
    }
    
    // Desabilitar watchdog durante inicialização (network pode tardar)
    watchdog_.disable();
    
    initHardware();
    // debugPrintConfigFile() agora chamada após SPIFFS.begin() em initHardware()
    debugPrintConfigFile();
    
    // Carregar ativação PRO (Ed25519) da NVS
    load_activation_from_nvs();
    g_system_state.pro_enabled = g_pro_enabled;
    
    // Inicializar histórico de energia
    EnergyHistory::init();
    
    initNetwork();
    
    // NTP/Timezone já configurado em initNetwork() após WiFi connect
    
    initServices();
    
    LOGI(TAG, "System ready and running!");
}

void SystemCore::run() {
    uint32_t now = millis();
    g_system_state.uptime_ms = now;

    // === MODO SETUP: loop mínimo para máxima estabilidade do AP ===
    if (g_system_state.mode == OperationMode::SETUP) {
        // Processar WiFi/DNS (Captive Portal) — prioridade máxima
        wifi_mgr_.update();
        
        // Processar HTTP requests
        http_server_.handleClient();
        
        // Botão (para reset, etc.)
        handleButtonInput();
        
        // Display
        static uint32_t last_display_setup = 0;
        if (now - last_display_setup >= 1000) {
            last_display_setup = now;
            updateDisplay();
        }
        
        // Auto-restart após 10 minutos em modo AP (recuperação automática)
        static uint32_t setup_start_ms = 0;
        if (setup_start_ms == 0) setup_start_ms = now;
        if (now - setup_start_ms >= 600000) { // 10 minutos
            LOGI(TAG, "AP mode timeout (10 min). Restarting...");
            delay(100);
            ESP.restart();
        }
        
        // Check for pending restart
        if (g_system_state.restart_required) {
            if (millis() - g_system_state.restart_request_time > 1000) {
                LOGI(TAG, "Rebooting system as requested...");
                delay(100);
                ESP.restart();
            }
        }
        
        // Yield para o stack WiFi processar pacotes AP
        delay(1);
        return;
    }

    // === MODO NORMAL ===
    watchdog_.feed();
    
    // Heartbeat log a cada 10 segundos (com heap monitoring)
    static uint32_t last_heartbeat = 0;
    if (now - last_heartbeat >= 10000) {
        LOGI(TAG, "Heartbeat - Up:%lus WiFi:%s Heap:%d/%d", 
             now / 1000, 
             WiFi.status() == WL_CONNECTED ? "OK" : "X",
             ESP.getFreeHeap(),
             ESP.getMinFreeHeap());
        last_heartbeat = now;
        
        // Heap crítico: reiniciar para evitar crash
        if (ESP.getFreeHeap() < 10000) {
            LOGE(TAG, "CRITICAL: Heap < 10KB! Restarting...");
            delay(100);
            ESP.restart();
        }

        // Web server health watchdog: DESATIVADO - causava reinícios indesejados
        // quando ninguém acedia à interface web (sem HA/browser)
        // O watchdog de hardware (60s) já protege contra bloqueios reais
        // if (g_system_state.last_http_served_ms > 0 && 
        //     WiFi.status() == WL_CONNECTED &&
        //     now - g_system_state.last_http_served_ms > 300000) {
        //     LOGE(TAG, "WEB WATCHDOG: No HTTP served for 5 min while WiFi connected! Restarting...");
        //     delay(100);
        //     ESP.restart();
        // }
    }
    
    // NTP re-sync a cada 24h para manter relógio preciso
    static uint32_t last_ntp_sync = 0;
    if (now - last_ntp_sync >= 86400000) { // 24 horas
        // configTzTime mantém o timezone configurado. configTime(0,0,...)
        // repunha o TZ para UTC a cada re-sync (setTimeZone interno),
        // o que fazia o relógio "desconfigurar" ~24h após o boot.
        configTzTime(g_config.timezone, g_config.ntp_server);
        LOGI(TAG, "NTP re-sync triggered");
        last_ntp_sync = now;
    }

    // Update a cada 100ms
    if ((now - last_update_ms_) >= 100) {
        last_update_ms_ = now;
        handleButtonInput();
        updateSensors();
        updateLoadMeter();
        updatePower();
        updateDisplay();
        updateMQTT();
    }
    
    http_server_.updateSystemState(g_system_state);
    http_server_.handleClient();
    
    wifi_mgr_.update();
    g_system_state.wifi_connected = (WiFi.status() == WL_CONNECTED);

    // DuckDNS — verificar a cada N minutos
    updateDuckDNS();
    
    led_driver_.update();
    pwm_driver_.update();

    // Flush dirty config to flash (throttled: save after 30s of no changes)
    // config_dirty_time==0 significa "gravar JÁ" (usado pelos comandos MQTT
    // que correm na task dedicada e não podem escrever flash directamente)
    if (g_system_state.config_dirty &&
        (g_system_state.config_dirty_time == 0 ||
         (millis() - g_system_state.config_dirty_time > 30000))) {
        ConfigManager::save(g_config);
        g_system_state.config_dirty = false;
        LOGI(TAG, "Config saved to flash (throttled)");
    }

    // Check for pending restart
    if (g_system_state.restart_required) {
        if (millis() - g_system_state.restart_request_time > 1000) {
            LOGI(TAG, "Rebooting system as requested...");
            delay(100);
            ESP.restart();
        }
    }
    
    // Yield CPU to prevent busy-loop and reduce power consumption
    delay(1);
}

void SystemCore::initHardware() {
    Serial.println("--- Starting Hardware Initialization ---");
    
    // Initialize NVS (Non-Volatile Storage) for atomic config storage
    // This MUST be done before SPIFFS and before loading config
    if (ConfigManager::initNVS()) {
        Serial.println("[SUCCESS] NVS Initialized (atomic config storage ready)");
    } else {
        Serial.println("[WARNING] NVS init failed - will use SPIFFS only");
    }
    
    // Iniciar sistema de ficheiros
    if (!SPIFFS.begin(true)) {
        Serial.println("[ERROR] SPIFFS Mount Failed");
    } else {
        Serial.println("[SUCCESS] SPIFFS Mounted");
        // Só apagar /config.json no primeiro arranque após flash
        if (SPIFFS.exists("/firstboot.flag")) {
            if (SPIFFS.exists("/config.json")) {
                SPIFFS.remove("/config.json");
                Serial.println("[INFO] /config.json removido para forçar modo AP (primeiro boot)");
            }
            // Also erase NVS on first boot for clean slate
            NVSConfig::erase();
            Serial.println("[INFO] NVS erased (first boot)");
            SPIFFS.remove("/firstboot.flag");
            Serial.println("[INFO] /firstboot.flag removido");
        }
        // Verificar se os ficheiros existem
        if (SPIFFS.exists("/index.html.gz") || SPIFFS.exists("/index.html")) {
            Serial.println("[INFO] index.html found!");
        } else {
            Serial.println("[ERROR] index.html NOT FOUND in SPIFFS!");
        }
        // Carregar configuração (tries NVS first, then SPIFFS)
        if (ConfigManager::load(g_config)) {
            Serial.println("[INFO] Config loaded successfully");
            config_ = g_config; // Sincronizar membro com global
        } else {
            Serial.println("[ERRO] Falha ao carregar config! A forçar defaults.");
            ConfigManager::resetToDefaults(g_config);
            ConfigManager::save(g_config);
            config_ = g_config;
        }
        // v2.0.x fix: restaurar potência/duração globais do Boost persistidas
        // (painel Boost da UI + entidades HA). Antes viviam só em RAM com
        // default fixo de 80% — o setting do utilizador perdia-se no reboot.
        g_system_state.boost_duty_pct = g_config.boost_duty_pct;
        g_system_state.boost_duration_min = g_config.boost_duration_min;
        // v2.0 fix: curar canais presos em BOOST após reboot (boost é estado RAM).
        // Se a config foi gravada durante um boost, os canais ficam em BOOST no
        // flash; após reboot o prev-mode perde-se (OFF por defeito) e o canal
        // nunca mais voltava a AUTO — sintoma: seletor em AUTO mas sem aquecer.
        for (uint8_t bi = 0; bi < 4; bi++) {
            if (g_config.pwm.channels[bi].enabled &&
                g_config.pwm.channels[bi].mode == LoadMode::BOOST) {
                LoadMode safe = (bi == 0) ? g_config.pwm.mode : LoadMode::AUTO;
                LOGW(TAG, "CH%d stuck in BOOST after reboot — revert to mode %d", bi + 1, (int)safe);
                g_config.pwm.channels[bi].mode = safe;
                g_system_state.ch_boost_started_ms[bi] = 0;
                g_system_state.config_dirty = true;
                g_system_state.config_dirty_time = millis();
            }
        }
        // Log SSID lido do arquivo (sem password por segurança)
        Serial.print("[DEBUG] WiFi SSID: ");
        Serial.println(g_config.wifi.ssid);
        Serial.println("[DEBUG] WiFi Password: ****");
    }
    
    // Iniciar timer do display
    last_interaction_ms_ = millis();

    // PWM para carga
    pwm_driver_.init(config_.pwm.frequency);
    
    // Sensores de temperatura
    temp_sensor_.setOneWirePin(g_config.sensors.one_wire_pin);
    temp_sensor_.init();
    
    // LED de status
    led_driver_.init();
    led_driver_.blink(500);  // Piscar até estar ready
    
    // Botão
    button_driver_.init();
    
    // Relés
    relay_driver_.init();
    relay_driver_.allOff();
    
    // Display OLED
    oled_.init();
    oled_.drawSplash();
}

void SystemCore::initNetwork() {
    // Tentar conectar WiFi
    LOGI(TAG, "Initializing WiFi with SSID: '%s'", config_.wifi.ssid);
    wifi_mgr_.init(config_.wifi);
    
    if (strlen(config_.wifi.ssid) > 0) {
        LOGI(TAG, "Attempting to connect to WiFi...");
        bool connected = wifi_mgr_.connect(config_.wifi.ssid, config_.wifi.password, config_.wifi.timeout_ms);
        
        // Retry once if first attempt failed (network may need time to respond)
        if (!connected) {
            LOGW(TAG, "First WiFi connection attempt failed. Retrying in 5 seconds...");
            delay(5000);
            connected = wifi_mgr_.connect(config_.wifi.ssid, config_.wifi.password, config_.wifi.timeout_ms);
        }
        
        // Backup Network fallback
        if (!connected && strlen(config_.wifi.ssid_backup) > 0) {
            LOGW(TAG, "Primary WiFi failed. Attempting Backup WiFi: '%s'...", config_.wifi.ssid_backup);
            connected = wifi_mgr_.connect(config_.wifi.ssid_backup, config_.wifi.password_backup, config_.wifi.timeout_ms);
        }

        if (connected) {
            g_system_state.wifi_connected = true;
            g_system_state.mode = OperationMode::NORMAL;
            Serial.print("WiFi connected: ");
            Serial.println(wifi_mgr_.getLocalIP());

            // MDNS Setup
            // Ensure any previous instance is stopped? No, just start.
            // Some routers/Windows need a moment after connection
            delay(100); 

            if (MDNS.begin("solardiverter")) {
                MDNS.addService("http", "tcp", 80);
                MDNS.addServiceTxt("http", "tcp", "board", "esp32");
                Serial.println("MDNS responder started (solardiverter.local)");
                LOGI(TAG, "mDNS responder started: http://solardiverter.local");
            } else {
                Serial.println("Error setting up MDNS responder!");
                LOGE(TAG, "mDNS setup failed");
            }

            // NetBIOS - Windows native name resolution (works without Bonjour)
            // Allows access via http://solardiverter on Windows
            if (NBNS.begin("solardiverter")) {
                Serial.println("NetBIOS started (http://solardiverter)");
                LOGI(TAG, "NetBIOS name registered: solardiverter");
            } else {
                LOGE(TAG, "NetBIOS setup failed");
            }

            // Init NTP (configTzTime aplica o TZ configurado e inicia o SNTP)
            configTzTime(config_.timezone, config_.ntp_server);
            LOGI(TAG, "NTP configured: Server=%s, TZ=%s", config_.ntp_server, config_.timezone);

        } else {
            // Falhou a conexão, entrar em modo setup
            wifi_mgr_.startAP("SolarDiverter-Setup");
            g_system_state.mode = OperationMode::SETUP;
            Serial.println("WiFi connection failed. AP started for setup.");
        }
    } else {
        // Sem configuração, iniciar AP
        wifi_mgr_.startAP("SolarDiverter-Setup");
        g_system_state.mode = OperationMode::SETUP;
        Serial.println("WiFi AP started for setup");
    }
    
    // Inicializar HTTP server - Passando wifi_mgr para gerir scans
    http_server_.begin(&wifi_mgr_);
    
    // Inicializar MQTT (se configurado) — ligação em task dedicada (background)
    // Não bloquear o arranque: se o broker estiver inacessível, connect() podia
    // demorar 15-30s dentro de initServices().
    if (config_.mqtt.enabled) {
        mqtt_mgr_.init(config_.mqtt, config_.device_name);
        mqtt_mgr_.setCommandCallback(handleMQTTCommand);
        mqtt_mgr_.startTask();
    }
}

void SystemCore::initServices() {
    // Load control
    load_ctrl_.init(pwm_driver_, config_.pwm);
    
    // Medidores de energia (Legados + Modular)
    setupSource();
    
    // DuckDNS updater
    duck_dns_.begin(config_.duckdns);
    if (config_.duckdns.enabled) {
        duck_dns_.forceUpdate(); // actualizar IP imediatamente ao arrancar
    }
    
    // Watchdog - desativado em modo SETUP/AP para evitar reinícios durante scans WiFi
    if (g_system_state.mode == OperationMode::NORMAL) {
        watchdog_.init(60000);  // 60s timeout para debug
        g_system_state.mode = OperationMode::NORMAL;
        led_driver_.on();
    } else {
        // Em modo AP/SETUP, não iniciar watchdog
        led_driver_.blink(200);
    }
}

void SystemCore::handleButtonInput() {
    button_driver_.update();
    ButtonEvent evt = button_driver_.getEvent();
    if (evt != ButtonEvent::NONE) {
        Serial.printf("[BUTTON] Event: %d\n", (int)evt);
    }
    // Se houver qualquer interacção, reset ao timer do ecrã
    if (evt != ButtonEvent::NONE || button_driver_.isPressed()) {
        last_interaction_ms_ = millis();
        if (!is_display_on_) {
            // Ligar ecrã e mostrar página de energia (default)
            oled_.displayOn();
            is_display_on_ = true;
            current_display_page_ = DisplayPage::ENERGY;
            display_update_needed_ = true;
            Serial.println("[OLED] Display ON, page set to ENERGY");
            return; // Consome o evento para apenas ligar o ecrã
        }
    }
    // Short Press - alterna entre páginas (só se ecrã já está ligado)
    if (evt == ButtonEvent::SHORT_PRESS) {
        // Alternar página: ENERGY -> TEMPERATURES -> INFO -> ENERGY
        if (current_display_page_ == DisplayPage::ENERGY) {
            current_display_page_ = DisplayPage::TEMPERATURES;
            Serial.println("[OLED] Switched to TEMPERATURES page");
        } else if (current_display_page_ == DisplayPage::TEMPERATURES) {
            current_display_page_ = DisplayPage::INFO;
            Serial.println("[OLED] Switched to INFO page");
        } else {
            current_display_page_ = DisplayPage::ENERGY;
            Serial.println("[OLED] Switched to ENERGY page");
        }
        display_update_needed_ = true;
    }
    
    // 2s = Mudança de modo, 10s = Factory Reset
    if (evt == ButtonEvent::LONG_PRESS_2S) { // 2s hold = modo switch
        // Alternar PWM Mode: OFF -> AUTO -> MANUAL -> OFF
        switch (g_config.pwm.mode) {
            case LoadMode::OFF:
                g_config.pwm.mode = LoadMode::MANUAL;
                oled_.drawError("Mode: MANUAL"); 
                break;
             case LoadMode::MANUAL:
                g_config.pwm.mode = LoadMode::AUTO;
                oled_.drawError("Mode: AUTO");
                break;
            case LoadMode::AUTO:
                g_config.pwm.mode = LoadMode::OFF;
                oled_.drawError("Mode: OFF");
                break;
        }
        ConfigManager::save(g_config);
        delay(1000); // Dar tempo para ler mensagem OLED
        display_update_needed_ = true;
        
    } else if (evt == ButtonEvent::LONG_PRESS_10S) {
        // Factory Reset
        oled_.drawError("Factory Reset...");
        delay(2000);
        ConfigManager::resetToDefaults(g_config);
        ConfigManager::save(g_config);
        wifi_mgr_.disconnect(); // Desligar WiFi para garantir limpeza
        ESP.restart();
    }
}

void SystemCore::updateSensors() {
    // Iniciar conversão de temperatura
    static uint32_t last_temp_start = 0;
    static bool conversion_read = true; // Guard: only read once per conversion
    
    if ((millis() - last_temp_start) > 1000) {
        temp_sensor_.startConversion();
        last_temp_start = millis();
        conversion_read = false; // New conversion started, needs reading
    }
    
    // Ler se conversão completou (only once per cycle)
    if (!conversion_read && temp_sensor_.isConversionComplete()) {
        conversion_read = true;
        temp_sensor_.readTemperatures();
        
        // Map based on Config IDs
        // "none" = explicitly disabled (no fallback), empty = fallback to index (compat)
        auto isSensorDisabled = [](const char* id) -> bool {
            return strcmp(id, "none") == 0 || strcmp(id, "disabled") == 0;
        };

        if (isSensorDisabled(config_.sensors.water_id)) {
            g_system_state.sensors.temp_water = 0.0f;
        } else if (strlen(config_.sensors.water_id) > 0) {
            g_system_state.sensors.temp_water = temp_sensor_.getTempByAddress(config_.sensors.water_id);
        } else {
            g_system_state.sensors.temp_water = temp_sensor_.getTemp1();
        }

        if (isSensorDisabled(config_.sensors.triac_id)) {
            g_system_state.sensors.temp_triac = NAN;  // Disabled: skip thermal protection
        } else if (strlen(config_.sensors.triac_id) > 0) {
            g_system_state.sensors.temp_triac = temp_sensor_.getTempByAddress(config_.sensors.triac_id);
        } else {
            // No triac_id configured: use getTemp2() only if a 2nd sensor exists, else NAN
            float t2 = temp_sensor_.getTemp2();
            g_system_state.sensors.temp_triac = (t2 > -100.0f && t2 < 150.0f) ? t2 : NAN;
        }

        if (isSensorDisabled(config_.sensors.env_id)) {
            g_system_state.sensors.temp_env = 0.0f;
        } else if (strlen(config_.sensors.env_id) > 0) {
            g_system_state.sensors.temp_env = temp_sensor_.getTempByAddress(config_.sensors.env_id);
        } else {
            g_system_state.sensors.temp_env = temp_sensor_.getTemp3();
        }

        if (isSensorDisabled(config_.sensors.extra_id)) {
            g_system_state.sensors.temp_extra = 0.0f;
        } else if (strlen(config_.sensors.extra_id) > 0) {
            g_system_state.sensors.temp_extra = temp_sensor_.getTempByAddress(config_.sensors.extra_id);
        } else {
            g_system_state.sensors.temp_extra = 0.0f;
        }

        if (isSensorDisabled(config_.sensors.extra2_id)) {
            g_system_state.sensors.temp_extra2 = 0.0f;
        } else if (strlen(config_.sensors.extra2_id) > 0) {
            g_system_state.sensors.temp_extra2 = temp_sensor_.getTempByAddress(config_.sensors.extra2_id);
        } else {
            g_system_state.sensors.temp_extra2 = 0.0f;
        }

        if (isSensorDisabled(config_.sensors.extra3_id)) {
            g_system_state.sensors.temp_extra3 = 0.0f;
        } else if (strlen(config_.sensors.extra3_id) > 0) {
            g_system_state.sensors.temp_extra3 = temp_sensor_.getTempByAddress(config_.sensors.extra3_id);
        } else {
            g_system_state.sensors.temp_extra3 = 0.0f;
        }

        if (isSensorDisabled(config_.sensors.extra4_id)) {
            g_system_state.sensors.temp_extra4 = 0.0f;
        } else if (strlen(config_.sensors.extra4_id) > 0) {
            g_system_state.sensors.temp_extra4 = temp_sensor_.getTempByAddress(config_.sensors.extra4_id);
        } else {
            g_system_state.sensors.temp_extra4 = 0.0f;
        }

        if (isSensorDisabled(config_.sensors.extra5_id)) {
            g_system_state.sensors.temp_extra5 = 0.0f;
        } else if (strlen(config_.sensors.extra5_id) > 0) {
            g_system_state.sensors.temp_extra5 = temp_sensor_.getTempByAddress(config_.sensors.extra5_id);
        } else {
            g_system_state.sensors.temp_extra5 = 0.0f;
        }

        // Map sensor error states (disabled sensors never have errors)
        const uint8_t devCount = temp_sensor_.getDeviceCount();
        g_system_state.sensors.sensors_found = devCount;
        g_system_state.sensors.water_sensor_error = !isSensorDisabled(config_.sensors.water_id) && temp_sensor_.hasSensorErrorByAddress(config_.sensors.water_id);
        g_system_state.sensors.triac_sensor_error = !isSensorDisabled(config_.sensors.triac_id) && temp_sensor_.hasSensorErrorByAddress(config_.sensors.triac_id);
        g_system_state.sensors.env_sensor_error = !isSensorDisabled(config_.sensors.env_id) && temp_sensor_.hasSensorErrorByAddress(config_.sensors.env_id);
        g_system_state.sensors.extra_sensor_error = !isSensorDisabled(config_.sensors.extra_id) && temp_sensor_.hasSensorErrorByAddress(config_.sensors.extra_id);
        g_system_state.sensors.extra2_sensor_error = !isSensorDisabled(config_.sensors.extra2_id) && temp_sensor_.hasSensorErrorByAddress(config_.sensors.extra2_id);
        g_system_state.sensors.extra3_sensor_error = !isSensorDisabled(config_.sensors.extra3_id) && temp_sensor_.hasSensorErrorByAddress(config_.sensors.extra3_id);
        g_system_state.sensors.extra4_sensor_error = !isSensorDisabled(config_.sensors.extra4_id) && temp_sensor_.hasSensorErrorByAddress(config_.sensors.extra4_id);
        g_system_state.sensors.extra5_sensor_error = !isSensorDisabled(config_.sensors.extra5_id) && temp_sensor_.hasSensorErrorByAddress(config_.sensors.extra5_id);
            
        g_system_state.sensors.last_update_ms = millis();
    }
}

String SystemCore::getSensorsJson() {
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    
    for (uint8_t i = 0; i < temp_sensor_.getDeviceCount(); i++) {
         JsonObject obj = arr.add<JsonObject>();
         String addr = temp_sensor_.getAddressString(i);
         obj["address"] = addr;
         obj["temp"] = temp_sensor_.getTempByAddress(addr.c_str());
         
         // Helper: check if assigned
         if (addr.equalsIgnoreCase(config_.sensors.water_id)) obj["role"] = "water";
         else if (addr.equalsIgnoreCase(config_.sensors.triac_id)) obj["role"] = "triac";
         else if (addr.equalsIgnoreCase(config_.sensors.env_id)) obj["role"] = "env";
         else if (addr.equalsIgnoreCase(config_.sensors.extra_id)) obj["role"] = "extra";
         else if (addr.equalsIgnoreCase(config_.sensors.extra2_id)) obj["role"] = "extra2";
         else if (addr.equalsIgnoreCase(config_.sensors.extra3_id)) obj["role"] = "extra3";
         else if (addr.equalsIgnoreCase(config_.sensors.extra4_id)) obj["role"] = "extra4";
         else if (addr.equalsIgnoreCase(config_.sensors.extra5_id)) obj["role"] = "extra5";
         else obj["role"] = "unused";
    }
    String json;
    serializeJson(doc, json);
    return json;
}

String SystemCore::rescanSensors() {
    temp_sensor_.rescan();
    return getSensorsJson();
}

void SystemCore::setupSource() {
    if (energy_source_ != nullptr) {
        delete energy_source_;
        energy_source_ = nullptr;
    }

    energy_source_ = SourceFactory::createSource(config_.source.type, config_.source);
    if (energy_source_) {
        energy_source_->begin();
        LOGI(TAG, "Dynamic source initialized: %s", energy_source_->getName());
    } else if (strcmp(config_.source.type, "none") != 0 && strlen(config_.source.type) > 0) {
        LOGE(TAG, "Failed to initialize source: %s", config_.source.type);
    } else {
        LOGI(TAG, "No energy source configured (type=none). MANUAL/BOOST modes available.");
    }

    // Secondary PV sources (PRO) - up to 2 additional readers for PV power
    bool pv_en[2]   = { config_.source_pv1_enabled, config_.source_pv2_enabled };
    EnergySourceConfig* pv_cfg[2] = { &config_.source_pv1, &config_.source_pv2 };
    for (int i = 0; i < 2; i++) {
        if (energy_source_pv_[i] != nullptr) {
            delete energy_source_pv_[i];
            energy_source_pv_[i] = nullptr;
        }
        if (pv_en[i] && strlen(pv_cfg[i]->type) > 0 && strcmp(pv_cfg[i]->type, "none") != 0) {
            energy_source_pv_[i] = SourceFactory::createSource(pv_cfg[i]->type, *pv_cfg[i]);
            if (energy_source_pv_[i]) {
                energy_source_pv_[i]->begin();
                LOGI(TAG, "PV source #%d initialized: %s", i+1, energy_source_pv_[i]->getName());
            } else {
                LOGE(TAG, "Failed to initialize PV source #%d: %s", i+1, pv_cfg[i]->type);
            }
        }
    }

    // AC-coupled battery source (PRO)
    if (energy_source_battery_ != nullptr) {
        delete energy_source_battery_;
        energy_source_battery_ = nullptr;
    }
    if (config_.source_battery_enabled &&
        strlen(config_.source_battery.type) > 0 &&
        strcmp(config_.source_battery.type, "none") != 0) {
        energy_source_battery_ = SourceFactory::createSource(config_.source_battery.type, config_.source_battery);
        if (energy_source_battery_) {
            energy_source_battery_->begin();
            LOGI(TAG, "Battery source initialized: %s", energy_source_battery_->getName());
        } else {
            LOGE(TAG, "Failed to initialize battery source: %s", config_.source_battery.type);
        }
    }
}

void SystemCore::updateLoadMeter() {
    if (!g_config.load_meter_enabled || g_config.load_meter_ip[0] == '\0') {
        load_meter_state_.valid = false;
        return;
    }

    // Poll a cada 2 segundos
    static uint32_t last_lm_poll = 0;
    uint32_t now = millis();
    if ((now - last_lm_poll) < 2000) return;
    last_lm_poll = now;

    // Tentar Gen2/Gen3 primeiro (RPC), depois Gen1 (/status)
    bool parsed = false;
    float power = 0.0f;

    // Usa cliente fresco em cada tentativa para evitar estado sujo após 404/falha
    auto tryParse = [&](const String& url, bool rpc) -> bool {
        WiFiClient client;
        client.setTimeout(1500);
        HTTPClient http;
        http.setTimeout(1500);
        if (!http.begin(client, url)) { client.stop(); return false; }
        if (g_config.load_meter_username[0] != '\0') {
            http.setAuthorization(g_config.load_meter_username, g_config.load_meter_password);
        }
        int code = http.GET();
        if (code != HTTP_CODE_OK) { http.end(); client.stop(); return false; }

        JsonDocument doc;
        if (deserializeJson(doc, http.getStream())) { http.end(); client.stop(); return false; }
        http.end();
        client.stop();

        if (rpc) {
            // Gen2/Gen3: switch:0.apower  or  pm1:0.apower
            if (!doc["switch:0"]["apower"].isNull()) {
                power = doc["switch:0"]["apower"].as<float>(); return true;
            }
            if (!doc["pm1:0"]["apower"].isNull()) {
                power = doc["pm1:0"]["apower"].as<float>(); return true;
            }
            if (!doc["pm1:0"]["act_power"].isNull()) {
                power = doc["pm1:0"]["act_power"].as<float>(); return true;
            }
        } else {
            // Gen1: meters[0].power
            if (doc["meters"].is<JsonArray>() && doc["meters"].size() >= 1) {
                power = doc["meters"][0]["power"].as<float>(); return true;
            }
            // Gen1 EM (caso especial): emeters[0].power
            if (doc["emeters"].is<JsonArray>() && doc["emeters"].size() >= 1) {
                power = doc["emeters"][0]["power"].as<float>(); return true;
            }
        }
        return false;
    };

    String base = "http://";
    base += g_config.load_meter_ip;
    parsed = tryParse(base + "/rpc/Shelly.GetStatus", true);
    if (!parsed) parsed = tryParse(base + "/status", false);

    if (parsed) {
        load_meter_state_.power_w   = power;
        load_meter_state_.valid     = true;
        load_meter_state_.failures  = 0;
        load_meter_state_.last_ok_ms = millis();
        Serial.printf("[LoadMeter] %.1f W (real)\n", power);
    } else {
        if (load_meter_state_.failures < 255) load_meter_state_.failures++;
        if (load_meter_state_.failures >= 3)  load_meter_state_.valid = false;
    }
}

void SystemCore::updatePower() {
    
    // 1. Determine Power State/Source (Always update telemetry)
    bool source_ok = false;
    if (energy_source_) {
        watchdog_.feed(); // Feed watchdog before potentially blocking source call
        energy_source_->loop();
        
        // Check if source has valid/fresh data
        // Use source's getLastUpdateMs() if available, or hasError()
        uint32_t source_last_update = energy_source_->getLastUpdateMs();
        bool source_error = energy_source_->hasError();
        
        // Update global source error state for UI/API
        g_system_state.source_error = source_error;
        g_system_state.source_consecutive_failures = energy_source_->getConsecutiveFailures();
        
        // One-time warning when source enters error state
        static bool was_in_error = false;
        if (source_error && !was_in_error) {
            LOGW(TAG, "=== SOURCE ERROR: %s nao responde! Verifique IP/config do data source ===",
                 energy_source_->getName());
            was_in_error = true;
        } else if (!source_error && was_in_error) {
            LOGI(TAG, "=== SOURCE OK: %s voltou a responder ===", energy_source_->getName());
            was_in_error = false;
        }
        
        // Only update power readings if source is providing valid data
        // Stale data (>60s) or explicit error = don't update, let timeout trigger
        bool data_fresh = (millis() - source_last_update) < 60000;
        
        if (!source_error && data_fresh) {
            g_system_state.power.solar_production_w = energy_source_->getPvPower();
            g_system_state.power.grid_power_w = energy_source_->getGridPower();
            // Leituras próprias da fonte principal (ex.: Shelly EM com 2 pinças:
            // pinça 1 = rede, pinça 2 = PV) — expostas no bloco "Fonte de Dados" da UI
            g_system_state.power.source_grid_w = energy_source_->getGridPower();
            g_system_state.power.source_pv_w = energy_source_->getPvPower();
            g_system_state.power.battery_soc = energy_source_->getBatterySOC();
            
            float batt_power = energy_source_->getBatteryPower();
            if (g_config.source.invert_battery_sign) {
                batt_power = -batt_power;
            }
            g_system_state.power.battery_power_w = batt_power;

            // Consumo total da casa (e.g. Victron reg 817/818/819)
            g_system_state.power.house_power_w = energy_source_->getHousePower();
            
            // Dados por fase (sistemas trifásicos)
            const auto& cap = energy_source_->capabilities();
            g_system_state.power.has_phase_data = cap.has_phase_data;
            if (cap.has_phase_data) {
                g_system_state.power.phase1_power_w = energy_source_->getPhase1Power();
                g_system_state.power.phase2_power_w = energy_source_->getPhase2Power();
                g_system_state.power.phase3_power_w = energy_source_->getPhase3Power();
                g_system_state.power.phase_margin_w = energy_source_->getPhaseMargin();
            }
            
            g_system_state.power.last_update_ms = millis();  // Mark as fresh
            source_ok = true;
        } else {
            // Source error or stale data - log but don't update readings
            // This allows load_control timeout to trigger
            static uint32_t last_error_log = 0;
            if (millis() - last_error_log > 5000) {
                LOGW(TAG, "Source %s: error=%d, fresh=%d (last update %dms ago)",
                     energy_source_->getName(), source_error, data_fresh,
                     (millis() - source_last_update));
                last_error_log = millis();
            }
            // FIX (build 16+): fonte principal em erro => resetar as leituras da fonte
            // principal a 0. Sem isto, o valor anterior ficava "preso" e o PV secundário
            // (somado abaixo com `+= pv_sum`) acumulava indefinidamente, produzindo
            // valores absurdos e crescentes (ex.: solar_power a subir para 600000+ W).
            g_system_state.power.solar_production_w = 0.0f;
            g_system_state.power.grid_power_w = 0.0f;
            g_system_state.power.source_grid_w = 0.0f;
            g_system_state.power.source_pv_w = 0.0f;
            g_system_state.power.battery_power_w = 0.0f;
            g_system_state.power.house_power_w = 0.0f;
        }
    } else {
        // No energy source configured (type == "none" or empty):
        // Reset all power readings to zero so the UI shows no stale/simulated data
        if (strcmp(config_.source.type, "none") == 0 || strlen(config_.source.type) == 0) {
            g_system_state.power.solar_production_w = 0.0f;
            g_system_state.power.grid_power_w = 0.0f;
            g_system_state.power.source_grid_w = 0.0f;
            g_system_state.power.source_pv_w = 0.0f;
            g_system_state.power.excess_power_w = 0.0f;
            g_system_state.power.house_power_w = 0.0f;
            g_system_state.power.battery_power_w = 0.0f;
            g_system_state.power.battery_soc = 0.0f;
            g_system_state.power.phase1_power_w = 0.0f;
            g_system_state.power.phase2_power_w = 0.0f;
            g_system_state.power.phase3_power_w = 0.0f;
            g_system_state.power.has_phase_data = false;
            g_system_state.source_error = false;
            g_system_state.data_timeout = false;
        }
    }

    // Secondary PV sources (PRO): polling + aggregate replace solar_production_w
    {
        bool any_pv_active = false;
        float pv_sum = 0.0f;
        float pv_pw[2] = {0.0f, 0.0f};
        bool pv_err[2] = {false, false};
        bool pv_fresh_arr[2] = {false, false};
        for (int i = 0; i < 2; i++) {
            if (energy_source_pv_[i] == nullptr) continue;
            energy_source_pv_[i]->loop();
            uint32_t lu = energy_source_pv_[i]->getLastUpdateMs();
            bool err = energy_source_pv_[i]->hasError();
            // lu == 0 means never updated — not fresh until first successful poll
            bool fresh = (lu != 0) && ((millis() - lu) < 60000);
            pv_pw[i] = energy_source_pv_[i]->getPvPower();
            pv_err[i] = err;
            pv_fresh_arr[i] = fresh;
            if (!err && fresh) {
                pv_sum += fabsf(pv_pw[i]);  // soma absoluta: garante PV positivo mesmo com leituras negativas
                any_pv_active = true;
            }
        }
        g_system_state.power.pv1_power_w = pv_pw[0];
        g_system_state.power.pv2_power_w = pv_pw[1];
        g_system_state.power.pv1_error = pv_err[0];
        g_system_state.power.pv2_error = pv_err[1];
        g_system_state.power.pv1_fresh = pv_fresh_arr[0];
        g_system_state.power.pv2_fresh = pv_fresh_arr[1];
        if (any_pv_active) {
            // Agrega (soma) os PV secundários ao PV já lido pela fonte principal
            g_system_state.power.solar_production_w += pv_sum;
        }
    }

    // AC-coupled battery source (PRO): poll and override battery_soc / battery_power_w
    if (energy_source_battery_ != nullptr) {
        energy_source_battery_->loop();
        bool batt_err   = energy_source_battery_->hasError();
        bool batt_fresh = (millis() - energy_source_battery_->getLastUpdateMs()) < 60000;
        g_system_state.power.ac_battery_error = batt_err;
        if (!batt_err && batt_fresh) {
            // Override primary source SOC/power with external AC battery data
            g_system_state.power.battery_soc     = energy_source_battery_->getBatterySOC();
            g_system_state.power.battery_power_w = energy_source_battery_->getBatteryPower();
        }
    }

    static uint32_t last_schedule_check = 0;
    if (millis() - last_schedule_check > 1000) {
        last_schedule_check = millis();
        struct tm timeinfo;
        if (getLocalTime(&timeinfo)) {
            load_ctrl_.processSchedules(g_config.schedules, timeinfo, g_system_state.sensors.temp_water);
            
            // Energy history: check hour/day transitions
            EnergyHistory::checkTimeTransitions(timeinfo);
            
            // SOC history: record a sample every 30 minutes
            EnergyHistory::recordSoc(g_system_state.power.battery_soc);
            // Load power history: record a sample every 30 minutes
            float tw_rec = (g_config.sensors.water_id[0] != '\0' && !g_system_state.sensors.water_sensor_error)
                               ? g_system_state.sensors.temp_water : -1.0f;
            EnergyHistory::recordPower(g_system_state.power.load_power_w,
                                       g_system_state.power.solar_production_w,
                                       g_system_state.power.grid_power_w,
                                       tw_rec,
                                       g_system_state.channel_power_now);
            
            // Tariff: evaluate current period
            if (g_config.tariff.type != TariffType::NONE) {
                TariffPeriod period = TariffHelper::getCurrentPeriod(g_config.tariff, timeinfo);
                if (period != g_system_state.current_tariff_period) {
                    LOGI(TAG, "Tariff period changed: %s -> %s", 
                         TariffHelper::periodName(g_system_state.current_tariff_period),
                         TariffHelper::periodName(period));
                    g_system_state.current_tariff_period = period;
                }
            } else {
                g_system_state.current_tariff_period = TariffPeriod::UNKNOWN;
            }
        }
    }
    
    // 2.5 Boost timeout check
    if (g_system_state.boost_active && millis() > g_system_state.boost_end_ms) {
        g_system_state.boost_active = false;
        g_system_state.boost_duty = 0;
        // Restore per-channel modes (same cleanup as explicit cancel)
        for (uint8_t i = 0; i < 4; i++) {
            if (g_config.pwm.channels[i].enabled && g_config.pwm.channels[i].mode == LoadMode::BOOST) {
                g_config.pwm.channels[i].mode = g_system_state.ch_boost_prev_mode[i];
                g_system_state.ch_boost_started_ms[i] = 0;
            }
        }
        // Restore global mode
        g_config.pwm.mode = g_system_state.boost_prev_mode;
        g_system_state.pwm_mode = g_config.pwm.mode;
        LOGI(TAG, "Boost expired. Restored mode %d.", (int)g_config.pwm.mode);
        // v2.0 fix: persistir os modos restaurados — senão o flash pode ficar
        // com canais em BOOST gravados durante o boost e voltar preso no reboot
        g_system_state.config_dirty = true;
        g_system_state.config_dirty_time = millis();
    }

    // 2.6 Detecção de termostato saturado (termoacumulador cheio)
    if (g_config.thermostat_detect_enabled && g_config.pwm.mode != LoadMode::OFF) {
        float pwm_pct = (g_system_state.pwm_duty * 100.0f) / 255.0f;
        float grid = g_system_state.power.grid_power_w;
        float soc  = g_system_state.power.battery_soc;
        bool high_pwm  = (pwm_pct >= g_config.thermostat_pwm_min_pct);
        bool exporting = (grid < -g_config.thermostat_grid_export_w);
        bool batt_full = (g_config.thermostat_soc_max > 0.0f && soc > 0.0f && soc >= g_config.thermostat_soc_max);
        bool condition = high_pwm && (exporting || batt_full);
        if (condition) {
            if (g_system_state.thermostat_detect_start_ms == 0)
                g_system_state.thermostat_detect_start_ms = millis();
            if (!g_system_state.thermostat_open &&
                (millis() - g_system_state.thermostat_detect_start_ms) >= 120000UL) {
                g_system_state.thermostat_open = true;
                LOGI(TAG, "Thermostat open detected: PWM=%.0f%% grid=%.0fW SOC=%.0f%%",
                     pwm_pct, grid, soc);
            }
        } else {
            if (g_system_state.thermostat_open)
                LOGI(TAG, "Thermostat closed: resuming power history recording.");
            g_system_state.thermostat_open = false;
            g_system_state.thermostat_detect_start_ms = 0;
        }
    } else {
        // Feature disabled — always clear flag
        g_system_state.thermostat_open = false;
        g_system_state.thermostat_detect_start_ms = 0;
    }
    
    // 2.6 Energy accumulation (every cycle)
    EnergyHistory::accumulate(g_system_state.power.load_power_w);
    
    // 3. Update Load Control (Auto/Manual/Schedule)
    load_ctrl_.update(g_system_state.power.solar_production_w,
                      g_system_state.power.grid_power_w,
                      g_system_state.sensors.temp_triac,
                      g_config.sensors.triac_max_temp,
                      g_system_state.power.battery_soc);
    
    // 4. Sync State
    g_system_state.pwm_duty = load_ctrl_.getPWM();
    g_system_state.power.excess_power_w = load_ctrl_.getExcessPower();

    // 5. Estimate Load Consumption (per-channel sum using actual driver duty)
    //    Apenas canais activos contribuem; usa rated_load_w configurado por canal.
    //    Se load meter externo estiver activo e com dados frescos (<5s), usa leitura real.
    float total_load_w = 0.0f;
    for (uint8_t i = 0; i < 4; i++) {
        if (g_config.pwm.channels[i].enabled) {
            uint8_t d = pwm_driver_.getDuty(i);
            float p = (d / 255.0f) * g_config.pwm.channels[i].rated_load_w;
            g_system_state.channel_power_now[i] = p;
            total_load_w += p;
        } else {
            g_system_state.channel_power_now[i] = 0.0f;
        }
    }

    if (g_config.load_meter_enabled && load_meter_state_.valid &&
        (millis() - load_meter_state_.last_ok_ms) < 5000) {
        g_system_state.power.load_power_w = load_meter_state_.power_w;
        g_system_state.power.load_power_from_meter = true;
    } else {
        g_system_state.power.load_power_w = total_load_w;
        g_system_state.power.load_power_from_meter = false;
    }
    
    // Note: power.last_update_ms is now set ONLY when source provides fresh data (above)
    // This allows load_control timeout detection to work correctly
    
    // Sync runtime-changeable config from global (web/MQTT can modify g_config at any time)
    config_.pwm.mode = g_config.pwm.mode;
    config_.pwm.manual_duty = g_config.pwm.manual_duty;
    config_.pwm.max_duty = g_config.pwm.max_duty;
    config_.sensors = g_config.sensors;
    config_.source = g_config.source;
    memcpy(config_.schedules, g_config.schedules, sizeof(config_.schedules));
    
    g_system_state.pwm_mode = config_.pwm.mode;

    // Log de monitorização na Serial (a cada 2 segundos)
    static uint32_t last_power_log = 0;
    if (millis() - last_power_log > 2000) {
        LOGI(TAG, "DATA - Grid: %.1f W, Solar: %.1f W, SOC: %.0f%%, Duty: %d%%, Excess: %.1f W%s", 
             g_system_state.power.grid_power_w, 
             g_system_state.power.solar_production_w,
             g_system_state.power.battery_soc,
             (g_system_state.pwm_duty * 100) / 255,
             g_system_state.power.excess_power_w,
             load_ctrl_.isScheduleActive() ? " [SCHED]" : "");

        last_power_log = millis();
    }
}

void SystemCore::updateDisplay() {
    uint32_t now = millis();

    // Gestão de Energia do Display (Screen Saver)
    // Não desligar em modo SETUP/AP
    if (g_config.display_timeout_s > 0 && g_system_state.mode != OperationMode::SETUP) {
        if (is_display_on_ && (now - last_interaction_ms_ > g_config.display_timeout_s * 1000)) {
            oled_.displayOff();
            is_display_on_ = false;
        } 
        // Nota: re-ligar é tratado no handleButtonInput
    } else {
        // Timeout 0 = Sempre ligado
        if (!is_display_on_) {
            oled_.displayOn();
            is_display_on_ = true;
        }
    }

    if (!is_display_on_) return;

    // Atualização visual (500ms refresh rate)
    static uint32_t last_draw = 0;
    if (display_update_needed_ || (now - last_draw) > 500) {
        last_draw = now;
        
        if (g_system_state.mode == OperationMode::SETUP) {
            oled_.drawAPMode("SolarDiverter-Setup", "192.168.4.1");
        } else {
            String current_ip = WiFi.localIP().toString();
            
            // Source error from real hasError() state
            bool source_error = g_system_state.source_error || (energy_source_ == nullptr);

            
            // Determine Source Name
            const char* display_name = "SDiverter"; 
            if (energy_source_ != nullptr) {
                display_name = energy_source_->getName();
            } else if (strcmp(config_.source.type, "none") == 0 || strlen(config_.source.type) == 0) {
                display_name = "Sem fonte";
            } else if (strlen(config_.source.type) > 0) {
                 display_name = config_.source.type;
            }

            // Desenhar página actual
            // BOOST overrides current page automatically
            if (g_system_state.boost_active) {
                oled_.drawBoost(g_system_state);
            } else if (current_display_page_ == DisplayPage::BOOST) {
                // Boost ended — fall back to energy page
                current_display_page_ = DisplayPage::ENERGY;
                oled_.drawStatusEnergy(g_system_state, current_ip.c_str(), display_name, source_error);
            } else if (current_display_page_ == DisplayPage::TEMPERATURES) {
                oled_.drawStatusTemperatures(
                    g_system_state,
                    current_ip.c_str(),
                    display_name
                );
            } else if (current_display_page_ == DisplayPage::INFO) {
                oled_.drawInfoPage(
                    g_system_state,
                    current_ip.c_str()
                );
            } else {
                oled_.drawStatusEnergy(
                    g_system_state,
                    current_ip.c_str(),
                    display_name,
                    source_error
                );
            }
        }
        display_update_needed_ = false;
    }
    
    // Heartbeat a cada 5s
    if (++heartbeat_counter_ >= 50) {
        led_driver_.heartbeat();
        heartbeat_counter_ = 0;
    }
}

void SystemCore::updateMQTT() {
    // MQTT corre em task dedicada (core 0) — ver MQTTManager::mqttTaskFn.
    // A task trata: ligação/reconexão, deteção de mudanças de config via hash,
    // processamento de comandos e publicação de estado (throttle 2s).
    // O loop principal apenas:
    //  1. Inicia a task lazy (MQTT activado via web após o boot)
    if (g_config.mqtt.enabled) {
        mqtt_mgr_.startTask();  // no-op se a task já estiver a correr
    }
    //  2. Reflete o estado da ligação para o UI/status
    g_system_state.mqtt_connected = mqtt_mgr_.isConnected();
}

// Callback estático para processar comandos MQTT do Home Assistant
void handleMQTTCommand(const char* command, const char* payload) {
    LOGI("MQTT", "Command received: %s = %s", command, payload);
    
    // Protecção: Ignorar comandos de modo nos primeiros 30 segundos após boot
    // Evita que mensagens retidas ou estados salvos do HA forcem modo OFF
    static bool boot_protection_active = true;
    static uint32_t boot_time = 0;
    if (boot_time == 0) boot_time = millis();
    
    if (boot_protection_active && (millis() - boot_time) < 30000) {
        // Only block "OFF" — prevents retained OFF from overriding AUTO on boot.
        // AUTO and MANUAL are safe and should be applied immediately.
        if (strcmp(command, "mode") == 0 && strcmp(payload, "OFF") == 0) {
            LOGI("MQTT", "BLOCKED: mode=OFF during boot protection (first 30s)");
            return;
        }
    } else {
        boot_protection_active = false;
    }
    
    if (strcmp(command, "mode") == 0) {
        // Determine new mode first
        LoadMode new_mode = g_config.pwm.mode; // default: no change
        if (strcmp(payload, "OFF") == 0) new_mode = LoadMode::OFF;
        else if (strcmp(payload, "AUTO") == 0) new_mode = LoadMode::AUTO;
        else if (strcmp(payload, "MANUAL") == 0) new_mode = LoadMode::MANUAL;

        // Cancel boost ONLY if the mode is actually CHANGING.
        // Prevents HA SELECT entity re-confirmation (same mode) from killing an active boost.
        if (g_system_state.boost_active && new_mode != g_config.pwm.mode) {
            g_system_state.boost_active = false;
            g_system_state.boost_duty = 0;
            for (uint8_t i = 0; i < 4; i++) {
                if (g_config.pwm.channels[i].enabled && g_config.pwm.channels[i].mode == LoadMode::BOOST) {
                    g_config.pwm.channels[i].mode = g_system_state.ch_boost_prev_mode[i];
                    g_system_state.ch_boost_started_ms[i] = 0;
                }
            }
            LOGI("MQTT", "Boost cancelled by mode change (%d -> %d)", (int)g_config.pwm.mode, (int)new_mode);
        }
        LoadMode old_mode = g_config.pwm.mode;
        g_config.pwm.mode = new_mode;
        // Mirror mode to Channel 0 — only when boost is NOT active (boost manages channel modes itself)
        if (g_config.pwm.channels[0].enabled && !g_system_state.boost_active) {
            g_config.pwm.channels[0].mode = g_config.pwm.mode;
            if (g_config.pwm.mode == LoadMode::MANUAL) {
                // If global manual_duty was never set (0), inherit from channel default (178=70%)
                if (g_config.pwm.manual_duty == 0 && g_config.pwm.channels[0].manual_duty > 0) {
                    g_config.pwm.manual_duty = g_config.pwm.channels[0].manual_duty;
                }
                g_config.pwm.channels[0].manual_duty = g_config.pwm.manual_duty;
            }
        }
        // Update system state immediately for instant UI feedback
        g_system_state.pwm_mode = g_config.pwm.mode;
        LOGI("MQTT", "Mode changed: %d -> %d, manual_duty=%d%%", (int)old_mode, (int)g_config.pwm.mode,
             (g_config.pwm.manual_duty * 100) / 255);
        g_system_state.config_dirty = true;
        g_system_state.config_dirty_time = millis();
    } 
    else if (strcmp(command, "manual_duty") == 0) {
        int pct = atoi(payload);
        if (pct >= 0 && pct <= 100) {
            g_config.pwm.manual_duty = (pct * 255) / 100;
            // Keep channel 0 in sync (same as HTTP handler for pwm_manual_duty)
            if (g_config.pwm.channels[0].enabled && g_config.pwm.channels[0].mode == LoadMode::MANUAL) {
                g_config.pwm.channels[0].manual_duty = g_config.pwm.manual_duty;
            }
            // Throttle flash writes: mark dirty, save handled in main loop
            g_system_state.config_dirty = true;
            g_system_state.config_dirty_time = millis();
        }
    }
    else if (strcmp(command, "max_duty") == 0) {
        int pct = atoi(payload);
        if (pct >= 0 && pct <= 100) {
            g_config.pwm.max_duty = (pct * 255) / 100;
            // Throttle flash writes: mark dirty, save handled in main loop
            g_system_state.config_dirty = true;
            g_system_state.config_dirty_time = millis();
        }
    }
    else if (strcmp(command, "boost") == 0) {
        // HA Switch: payload = "ON" or "OFF"
        // Legacy: payload = "duration_min,duty_pct" e.g. "120,80" or just "0" to cancel
        if (strcmp(payload, "ON") == 0) {
            // v2.0 fix: sem potência definida o boost só bloqueava o AUTO — ignorar
            if (g_system_state.boost_duty_pct == 0) {
                LOGW("MQTT", "Boost ON ignored: boost_power=0%% (set Boost Power first)");
                return;
            }
            // Activate boost — mirrors HTTP handler: also update channel configs
            if (!g_system_state.boost_active) {
                g_system_state.boost_prev_mode = g_config.pwm.mode;
            }
            g_system_state.boost_active = true;
            g_system_state.boost_end_ms = millis() + (uint32_t)g_system_state.boost_duration_min * 60000;
            g_system_state.boost_duty = (g_system_state.boost_duty_pct * 255) / 100;
            // Sync to channel configs (mirrors HTTP handleBoost)
            for (uint8_t i = 0; i < 4; i++) {
                if (g_config.pwm.channels[i].enabled) {
                    if (g_config.pwm.channels[i].mode != LoadMode::BOOST)
                        g_system_state.ch_boost_prev_mode[i] = g_config.pwm.channels[i].mode;
                    g_config.pwm.channels[i].mode = LoadMode::BOOST;
                    g_config.pwm.channels[i].boost_duration_min = g_system_state.boost_duration_min;
                    g_config.pwm.channels[i].boost_duty = g_system_state.boost_duty;
                    g_system_state.ch_boost_started_ms[i] = millis();
                }
            }
            LOGI("MQTT", "Boost ON: %d min at %d%%", g_system_state.boost_duration_min, g_system_state.boost_duty_pct);
        } else if (strcmp(payload, "OFF") == 0) {
            // Cancel boost — restore channel modes (mirrors HTTP cancel)
            if (g_system_state.boost_active) {
                g_config.pwm.mode = g_system_state.boost_prev_mode;
                for (uint8_t i = 0; i < 4; i++) {
                    if (g_config.pwm.channels[i].enabled && g_config.pwm.channels[i].mode == LoadMode::BOOST) {
                        g_config.pwm.channels[i].mode = g_system_state.ch_boost_prev_mode[i];
                        g_system_state.ch_boost_started_ms[i] = 0;
                    }
                }
            }
            g_system_state.boost_active = false;
            g_system_state.boost_duty = 0;
            // v2.0 fix: persistir os modos restaurados
            g_system_state.config_dirty = true;
            g_system_state.config_dirty_time = millis();
            LOGI("MQTT", "Boost OFF. Restored mode %d.", (int)g_config.pwm.mode);
        } else {
            // Legacy format: "duration_min,duty_pct" or "0" to cancel
            int duration_min = 0;
            int duty_pct = g_system_state.boost_duty_pct;
            
            char buf[32];
            strlcpy(buf, payload, sizeof(buf));
            char* comma = strchr(buf, ',');
            if (comma) {
                *comma = '\0';
                duration_min = atoi(buf);
                duty_pct = atoi(comma + 1);
            } else {
                duration_min = atoi(buf);
            }
            
            if (duration_min <= 0 || duty_pct <= 0) {
                if (g_system_state.boost_active) {
                    g_config.pwm.mode = g_system_state.boost_prev_mode;
                    // v2.0 fix: restaurar também os modos por canal (aqui faltava)
                    for (uint8_t i = 0; i < 4; i++) {
                        if (g_config.pwm.channels[i].enabled && g_config.pwm.channels[i].mode == LoadMode::BOOST) {
                            g_config.pwm.channels[i].mode = g_system_state.ch_boost_prev_mode[i];
                            g_system_state.ch_boost_started_ms[i] = 0;
                        }
                    }
                }
                g_system_state.boost_active = false;
                g_system_state.boost_duty = 0;
                // v2.0 fix: persistir os modos restaurados
                g_system_state.config_dirty = true;
                g_system_state.config_dirty_time = millis();
                LOGI("MQTT", "Boost CANCELLED. Restored mode %d.", (int)g_config.pwm.mode);
            } else {
                if (duty_pct < 0) duty_pct = 0;
                if (duty_pct > 100) duty_pct = 100;
                if (duration_min > 480) duration_min = 480;
                
                if (!g_system_state.boost_active) {
                    g_system_state.boost_prev_mode = g_config.pwm.mode;
                }
                g_system_state.boost_active = true;
                g_system_state.boost_end_ms = millis() + (uint32_t)duration_min * 60000;
                g_system_state.boost_duty = (duty_pct * 255) / 100;
                g_system_state.boost_duration_min = duration_min;
                g_system_state.boost_duty_pct = duty_pct;
                // Persistir potência/duração globais do Boost (sobrevivem a reboot)
                g_config.boost_duty_pct = (uint8_t)duty_pct;
                g_config.boost_duration_min = (uint16_t)duration_min;
                // v2.0.1 fix: gravar JÁ — o save diferido (30s) perdia os valores
                // se houvesse reboot/corte de energia antes disso.
                // (Comando corre na task MQTT — nunca escrever flash aqui;
                //  config_dirty_time=0 faz o loop principal gravar já, no próximo ciclo.)
                g_system_state.config_dirty = true;
                g_system_state.config_dirty_time = 0;
                LOGI("MQTT", "Boost ACTIVATED: %d min at %d%%", duration_min, duty_pct);
            }
        }
    }
    else if (strcmp(command, "boost_duration") == 0) {
        int val = atoi(payload);
        if (val >= 1 && val <= 480) {
            g_system_state.boost_duration_min = val;
            // Persistir duração global do Boost (sobrevive a reboot)
            g_config.boost_duration_min = (uint16_t)val;
            // v2.0.1 fix: gravar JÁ (evita perda em reboot/corte antes do save diferido).
            // (Comando corre na task MQTT — gravação diferida para o loop principal.)
            g_system_state.config_dirty = true;
            g_system_state.config_dirty_time = 0;
            // If boost is active, update end time and sync channels
            if (g_system_state.boost_active) {
                g_system_state.boost_end_ms = millis() + (uint32_t)val * 60000;
                for (uint8_t i = 0; i < 4; i++) {
                    if (g_config.pwm.channels[i].enabled && g_config.pwm.channels[i].mode == LoadMode::BOOST) {
                        g_config.pwm.channels[i].boost_duration_min = val;
                    }
                }
            }
            LOGI("MQTT", "Boost duration set to %d min", val);
        }
    }
    else if (strcmp(command, "boost_power") == 0) {
        int val = atoi(payload);
        if (val >= 0 && val <= 100) {
            g_system_state.boost_duty_pct = val;
            g_system_state.boost_duty = (val * 255) / 100;
            // Persistir potência global do Boost (sobrevive a reboot)
            g_config.boost_duty_pct = (uint8_t)val;
            // v2.0.1 fix: gravar JÁ (evita perda em reboot/corte antes do save diferido).
            // (Comando corre na task MQTT — gravação diferida para o loop principal.)
            g_system_state.config_dirty = true;
            g_system_state.config_dirty_time = 0;
            // Sync to channels currently in BOOST mode
            for (uint8_t i = 0; i < 4; i++) {
                if (g_config.pwm.channels[i].enabled && g_config.pwm.channels[i].mode == LoadMode::BOOST) {
                    g_config.pwm.channels[i].boost_duty = g_system_state.boost_duty;
                }
            }
            LOGI("MQTT", "Boost power set to %d%%", val);
        }
    }
}

void SystemCore::setMode(OperationMode mode) {
    g_system_state.mode = mode;
    
    switch (mode) {
        case OperationMode::SAFE_MODE:
            led_driver_.blink(500);
            break;
        case OperationMode::NORMAL:
            led_driver_.on();
            break;
        case OperationMode::SETUP:
            led_driver_.blink(200);
            break;
        default:
            break;
    }
}

void SystemCore::updateDuckDNS() {
    // Sincronizar config se foi alterada via UI
    static bool duckdns_enabled_last = false;
    if (g_config.duckdns.enabled != duckdns_enabled_last) {
        duck_dns_.begin(g_config.duckdns);
        if (g_config.duckdns.enabled) duck_dns_.forceUpdate();
        duckdns_enabled_last = g_config.duckdns.enabled;
    }
    duck_dns_.update();
}
