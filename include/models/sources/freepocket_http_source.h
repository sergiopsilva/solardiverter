#ifndef FREEPOCKET_HTTP_SOURCE_H
#define FREEPOCKET_HTTP_SOURCE_H

#include "models/energy_source.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <ArduinoJson.h>

/**
 * FreePocket HTTP Source
 * 
 * FreePocket is custom firmware for ESP32 that replaces the Solax Pocket WiFi
 * Original project: https://freepocket.chrisoft.io/
 * 
 * Typical credentials: admin / sentmenat (configure in UI)
 * API endpoint: /json (same as FreeDS)
 */
class FreePocketHttpSource : public EnergySource {
public:
    FreePocketHttpSource(const char* ip, const char* user = "admin", const char* pass = "") 
        : ip_(ip), user_(user), pass_(pass) {}

    void begin() override {
        Serial.printf("[Source] FreePocket HTTP initialized at %s\n", ip_.c_str());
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
    
    const char* getName() const override { return "FreePocket HTTP"; }
    bool hasError() const override { return has_error_; }
    bool isOnline() override { return !has_error_; }

private:
    void poll() {
        HTTPClient http;
        WiFiClient client;
        
        // FreePocket uses same /json endpoint as FreeDS
        String url = "http://" + ip_ + "/json";
        
        http.setTimeout(1500);
        http.begin(client, url);
        
        // Add basic auth if credentials provided
        if (user_.length() > 0 && pass_.length() > 0) {
            http.setAuthorization(user_.c_str(), pass_.c_str());
        }
        
        int httpCode = http.GET();
        if (httpCode == HTTP_CODE_OK) {
            JsonDocument doc;
            DeserializationError error = deserializeJson(doc, http.getString());
            
            if (!error) {
                has_error_ = false;
                consecutive_failures_ = 0;
                
                // Parse FreePocket /json endpoint (same structure as FreeDS)
                JsonObject inverter = doc["Inverter"];
                if (inverter) {
                    pv_power_ = inverter["wsolar"].as<float>();
                    grid_power_ = inverter["wgrid"].as<float>();
                    battery_soc_ = inverter["invSoC"] | 0.0f;
                    
                    // FreePocket/Solax convention: positive = discharge
                    // SolarDiverter convention: positive = charge
                    // User can configure invert_battery_sign if needed
                    battery_power_ = inverter["wbattery"] | 0.0f;
                }
            } else {
                has_error_ = true;
                consecutive_failures_++;
            }
        } else {
            has_error_ = true;
            consecutive_failures_++;
        }
        http.end();
    }

    String ip_;
    String user_;
    String pass_;
    float pv_power_ = 0;
    float grid_power_ = 0;
    float battery_soc_ = 0;
    float battery_power_ = 0;
    uint32_t last_poll_ = 0;
    bool has_error_ = true;
    uint8_t consecutive_failures_ = 0;
};

#endif
