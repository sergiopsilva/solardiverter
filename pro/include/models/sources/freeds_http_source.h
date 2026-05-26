#ifndef FREEDS_HTTP_SOURCE_H
#define FREEDS_HTTP_SOURCE_H

#include "models/energy_source.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <ArduinoJson.h>

class FreedsHttpSource : public EnergySource {
public:
    FreedsHttpSource(const char* ip) : ip_(ip) {}

    void begin() override {
        Serial.printf("[Source] FreeDS HTTP initialized at %s\n", ip_.c_str());
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 3000;
        if (millis() - last_poll_ > interval) { // Poll every 2 seconds as it might be a local device
            poll();
            last_poll_ = millis();
        }
    }

    float getPvPower() const override { return pv_power_; }
    float getGridPower() const override { return grid_power_; }
    float getBatterySOC() const override { return battery_soc_; }
    float getBatteryPower() const override { return battery_power_; }
    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power = true,
            .has_soc = true,
            .has_ess_power = true,
            .has_max_charge_power = false
        };
    }
    const char* getName() const override { return "FreeDS HTTP"; }
    bool hasError() const override { return consecutive_failures_ >= 3; }
    bool isOnline() override { return consecutive_failures_ < 3; }

private:
    void poll() {
        HTTPClient http;
        WiFiClient client;
        client.setTimeout(2000);
        String url = "http://" + ip_ + "/json";
        
        http.setTimeout(2000);
        http.begin(client, url);
        
        int httpCode = http.GET();
        if (httpCode == HTTP_CODE_OK) {
            JsonDocument doc;
            DeserializationError error = deserializeJson(doc, http.getString());
            
            if (!error) {
                // Parse FreeDS /json endpoint (nested structure)
                // Inverter section
                JsonObject inverter = doc["Inverter"];
                if (inverter) {
                    pv_power_ = inverter["wsolar"].as<float>();
                    // FreeDS: wgrid já segue convenção + import, - export (igual ao SolarDiverter)
                    grid_power_ = inverter["wgrid"].as<float>();
                }
                
                // Battery (if available)
                // FreeDS convention: Check your FreeDS config - may need sign inversion
                // Our convention: Positive = charge, Negative = discharge
                // FreeDS typically follows Solax convention (positive = discharge)
                // so we INVERT the sign
                battery_soc_ = doc["Inverter"]["invSoC"] | 0.0f;
                float raw_batt = doc["Inverter"]["wbattery"] | 0.0f;
                battery_power_ = -raw_batt; // Invert sign
                consecutive_failures_ = 0;
                
                // Debug
                // Serial.printf("[FreeDS] PV: %.1f, Grid: %.1f\n", pv_power_, grid_power_);
            } else {
                consecutive_failures_++;
            }
        } else {
            consecutive_failures_++;
        }
        http.end();
        client.stop();
    }

    String ip_;
    float pv_power_ = 0;
    float grid_power_ = 0;
    float battery_soc_ = 0;
    float battery_power_ = 0;
    uint32_t last_poll_ = 0;
    uint8_t consecutive_failures_ = 0;
};

#endif
