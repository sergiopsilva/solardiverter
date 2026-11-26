#ifndef SHELLY_HTTP_SOURCE_H
#define SHELLY_HTTP_SOURCE_H

#include "models/energy_source.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>

class ShellyHttpSource : public EnergySource {
public:
    // pv_mode = true: usa canal 0 como fonte PV (para medidores PV dedicados)
    // pv_mode = false (default): canal 0 = rede, canal 1 = solar (comportamento original)
    ShellyHttpSource(const char* ip, bool pv_mode = false) : ip_(ip), pv_mode_(pv_mode) {}

    void begin() override {
        Serial.printf("[Source] Shelly HTTP initialized at %s (pv_mode=%d)\n", ip_.c_str(), pv_mode_);
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 3000;
        if (millis() - last_poll_ > interval) {
            poll();
            last_poll_ = millis();
        }
    }

    float getPvPower() const override { return pv_power_; }
    float getGridPower() const override { return grid_power_; }
    float getBatterySOC() const override { return 0; }
    float getBatteryPower() const override { return 0; }
    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power = true,
            .has_soc = false,
            .has_ess_power = false,
            .has_max_charge_power = false
        };
    }
    const char* getName() const override { return pv_mode_ ? "Shelly EM HTTP (PV)" : "Shelly EM HTTP"; }
    bool hasError() const override { return consecutive_failures_ >= 3; }
    bool isOnline() override { return consecutive_failures_ < 3; }
    uint8_t getConsecutiveFailures() const override { return consecutive_failures_; }
    uint32_t getLastUpdateMs() const override { return last_update_ms_; }

private:
    void poll() {
        WiFiClient client;
        client.setTimeout(2000);  // TCP connect timeout (prevents blocking on unreachable host)
        HTTPClient http;
        String url = "http://" + ip_ + "/status";

        http.setTimeout(2000);
        if (http.begin(client, url)) {
            int httpCode = http.GET();
            if (httpCode == HTTP_CODE_OK) {
                JsonDocument doc;
                DeserializationError error = deserializeJson(doc, http.getStream());
                
                if (!error) {
                    if (doc["emeters"].is<JsonArray>()) {
                        if (pv_mode_) {
                            // Modo PV: canal 0 é a produção solar (medidor dedicado a PV)
                            JsonObject emeter0 = doc["emeters"][0];
                            if (emeter0["is_valid"]) {
                                pv_power_ = fabsf(emeter0["power"].as<float>());
                                grid_power_ = 0;
                            }
                            Serial.printf("[Shelly PV] PV: %.2f W\n", pv_power_);
                        } else {
                            // Modo normal: canal 0 = rede, canal 1 = solar
                            JsonObject emeter0 = doc["emeters"][0];
                            if (emeter0["is_valid"]) {
                                grid_power_ = emeter0["power"].as<float>();
                            }
                            // Channel 1 - Solar (se existir)
                            if (doc["emeters"].size() >= 2) {
                                JsonObject emeter1 = doc["emeters"][1];
                                if (emeter1["is_valid"]) {
                                    pv_power_ = emeter1["power"].as<float>();
                                }
                            }
                            Serial.printf("[Shelly] Grid: %.2f W | Solar: %.2f W\n", grid_power_, pv_power_);
                        }
                        last_update_ms_ = millis();
                        consecutive_failures_ = 0;
                    } else {
                        Serial.println("[Shelly] JSON format mismatch (no emeters)");
                    }
                } else {
                    Serial.print("[Shelly] JSON Error: ");
                    Serial.println(error.c_str());
                consecutive_failures_++;
            }
            } else {
                Serial.printf("[Shelly] HTTP Error: %d\n", httpCode);
                consecutive_failures_++;
            }
            http.end();
        } else {
            Serial.println("[Shelly] Connection failed");
            consecutive_failures_++;
        }
        client.stop();  // Explicit socket release prevents pool exhaustion
    }

    String ip_;
    bool pv_mode_ = false;
    float grid_power_ = 0;
    float pv_power_ = 0;
    uint32_t last_poll_ = 0;
    uint32_t last_update_ms_ = 0;
    uint8_t consecutive_failures_ = 0;
};

#endif
