#ifndef SHELLY_HTTP_SOURCE_H
#define SHELLY_HTTP_SOURCE_H

#include "models/energy_source.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>

class ShellyHttpSource : public EnergySource {
public:
    ShellyHttpSource(const char* ip) : ip_(ip) {}

    void begin() override {
        Serial.printf("[Source] Shelly HTTP initialized at %s\n", ip_.c_str());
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
    const char* getName() const override { return "Shelly EM HTTP"; }
    bool hasError() const override { return consecutive_failures_ >= 3; }
    bool isOnline() override { return consecutive_failures_ < 3; }
    uint8_t getConsecutiveFailures() const override { return consecutive_failures_; }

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
                        // Channel 0 - Grid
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
    float grid_power_ = 0;
    float pv_power_ = 0;
    uint32_t last_poll_ = 0;
    uint8_t consecutive_failures_ = 0;
};

#endif
