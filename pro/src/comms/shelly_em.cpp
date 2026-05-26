#include "comms/shelly_em.h"
#include <ArduinoJson.h>
#include "logger.h"

#define TAG "SHELLY"

void ShellyEM::init(const ShellyEMConfig& config) {
    config_ = config;
    last_poll_ms_ = millis();
    LOGI(TAG, "Initialized for IP: %s", config_.ip);
}

bool ShellyEM::poll() {
    if (!config_.enabled) {
        // Log uma vez por minuto que está desativado
        static uint32_t last_warn = 0;
        if (millis() - last_warn > 60000) {
            LOGI(TAG, "Polling skipped: Shelly EM is DISABLED in config");
            last_warn = millis();
        }
        return false;
    }
    
    uint32_t now = millis();
    uint32_t effective_interval = (consecutive_failures_ >= 3) ? 15000 : config_.poll_interval_ms;
    if ((now - last_poll_ms_) < effective_interval) {
        return false;  // Ainda não é tempo de fazer polling
    }
    
    last_poll_ms_ = now;
    
    WiFiClient client;
    client.setTimeout(1500);  // Timeout de 1.5 segundos para evitar watchdog
    
    if (!client.connect(config_.ip, config_.port, 1500)) {  // Timeout de 1.5s no connect
        LOGE(TAG, "Connection failed to %s (timeout or unreachable)", config_.ip);
        consecutive_failures_++;
        return false;
    }
    
    // Usar endpoint /status para ler ambos os canais
    String url = "/status";
    
    // HTTP GET request
    client.print(String("GET ") + url + " HTTP/1.1\r\n");
    client.print(String("Host: ") + config_.ip + "\r\n");
    client.print("Connection: close\r\n\r\n");
    
    // Timeout para leitura
    uint32_t timeout = millis();
    while (client.connected() && !client.available()) {
        if (millis() - timeout > 1500) {
            client.stop();
            consecutive_failures_++;
            return false;
        }
        delay(10);
    }

    // Pular cabeçalhos HTTP
    if (!client.find("\r\n\r\n")) {
        client.stop();
        consecutive_failures_++;
        return false;
    }
    
    // Ler todo o payload antes de fechar a conexão (evita socket leak)
    String payload;
    payload.reserve(512);
    while (client.available()) {
        payload += (char)client.read();
    }
    
    // CRÍTICO: Fechar cliente completamente ANTES de processar
    client.stop();
    client.flush();
    delay(10);  // Dar tempo ao LwIP para libertar o socket
    
    // Agora fazer parse do JSON após o socket estar fechado
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, payload);
    
    if (error) {
        LOGE(TAG, "JSON Parse Error: %s", error.c_str());
        consecutive_failures_++;
        return false;
    }
    
    // Shelly EM tem um array "emeters" com status de cada canal
    if (doc["emeters"].is<JsonArray>()) {
        JsonArray emeters = doc["emeters"];
        if (emeters.size() >= 1) {
            power_ch0_ = emeters[0]["power"] | 0.0f;
        }
        if (emeters.size() >= 2) {
            power_ch1_ = emeters[1]["power"] | 0.0f;
        }
        consecutive_failures_ = 0;
        return true;
    }
    
    return false;
}
