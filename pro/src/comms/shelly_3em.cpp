#include "comms/shelly_3em.h"

void Shelly3EM::init(const Shelly3EMConfig& config) {
    config_ = config;
    last_poll_ms_ = millis();
}

bool Shelly3EM::poll() {
    if (!config_.enabled) {
        return false;
    }
    
    uint32_t now = millis();
    uint32_t effective_interval = (consecutive_failures_ >= 3) ? 15000 : config_.poll_interval_ms;
    if ((now - last_poll_ms_) < effective_interval) {
        return false;
    }
    
    last_poll_ms_ = now;
    
    // Query all 3 phases via /status endpoint (returns all data at once)
    WiFiClient client;
    client.setTimeout(1500);
    if (!client.connect(config_.ip, config_.port, 1500)) {
        consecutive_failures_++;
        return false;
    }
    
    client.print("GET /status HTTP/1.1\r\n");
    client.print(String("Host: ") + config_.ip + "\r\n");
    client.print("Connection: close\r\n\r\n");
    
    // Wait for data with timeout
    unsigned long start = millis();
    while (!client.available()) {
        if (millis() - start > 1500) {
            client.stop();
            consecutive_failures_++;
            return false;
        }
        delay(10);
    }
    
    String payload = "";
    bool headers_passed = false;
    
    while (client.available()) {
        String line = client.readStringUntil('\n');
        if (headers_passed) {
            payload += line;
        }
        if (line == "\r") {
            headers_passed = true;
        }
    }
    
    // CRÍTICO: Fechar cliente completamente (evita socket leak no LwIP)
    client.stop();
    client.flush();
    delay(10);  // Dar tempo ao LwIP para libertar o socket
    
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, payload);
    
    if (error) {
        consecutive_failures_++;
        return false;
    }
    
    // Shelly 3EM /status returns "emeters" array with 3 phases
    if (doc["emeters"].is<JsonArray>()) {
        JsonArray emeters = doc["emeters"].as<JsonArray>();
        if (emeters.size() >= 1) phase1_power_ = emeters[0]["power"] | 0.0f;
        if (emeters.size() >= 2) phase2_power_ = emeters[1]["power"] | 0.0f;
        if (emeters.size() >= 3) phase3_power_ = emeters[2]["power"] | 0.0f;
    }
    
    // Total power (sum of all phases, not average)
    avg_power_ = phase1_power_ + phase2_power_ + phase3_power_;
    consecutive_failures_ = 0;
    
    return true;
}
