#ifndef SOLAX_HTTP_SOURCE_H
#define SOLAX_HTTP_SOURCE_H

#include "models/energy_source.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>

/**
 * @brief Integration for Solax Inverters via HTTP API (Pocket WiFi)
 * 
 * This integration connects to the local API provided by the Solax Pocket WiFi dongle.
 * It requires a password to access the real-time data endpoint.
 * The process usually involves making a POST request with the password to the base URL
 * and then a GET request to a specific data endpoint.
 */
class SolaxHttpSource : public EnergySource {
public:
    /**
     * @param ip The IP address of the Solax Pocket WiFi dongle.
     * @param password The password for the local API (usually the registration password).
     */
    SolaxHttpSource(const char* ip, const char* username, const char* password) 
        : ip_(ip), username_(username), password_(password) {}

    void begin() override {
        Serial.printf("[Source] Solax HTTP initialized for IP: %s\n", ip_.c_str());
    }

    void loop() override {
        // Poll for new data every 5 seconds
        uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 5000;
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
    const char* getName() const override { return "Solax HTTP"; }
    bool hasError() const override { return has_error_; }
    bool isOnline() override { return !hasError(); }

private:
    void poll() {
        HTTPClient http;
        String url = "http://" + ip_ + "/api/realTimeData.htm";

        // The Solax API typically requires a POST request with the password.
        // The exact format can vary, but "optType=httpGet&pwd=[password]" is common.
        String payload = "optType=ReadRealTimeData";
        if (username_.length() > 0) {
            payload += "&usr=" + username_;
        }
        payload += "&pwd=" + password_;
        
        http.setTimeout(2000);
        http.begin(wifi_client_, url);
        http.addHeader("Content-Type", "application/x-www-form-urlencoded");
        
        int httpCode = http.POST(payload);
        
        if (httpCode == HTTP_CODE_OK) {
            JsonDocument doc;
            DeserializationError error = deserializeJson(doc, http.getString());
            
            if (!error) {
                // Check if the response contains the expected data
                if (doc["Data"].is<JsonArray>()) {
                    // Data is often in a nested array
                    JsonArray data = doc["Data"].as<JsonArray>();
                    
                    // Register mapping can vary. Common values:
                    // 0: Grid Voltage
                    // 1: Grid Current
                    // 2: Grid Power (feedinpower) -> Negative is export
                    // 6: PV1 Power
                    // 7: PV2 Power
                    // 9: Battery SOC
                    // 10: Battery Power -> Negative is discharge
                    
                    // Sum of PV powers
                    pv_power_ = data[6].as<float>() + data[7].as<float>();
                    
                    // Grid power: Solax reports negative for export. We need to invert it.
                    grid_power_ = -data[2].as<float>();
                    
                    battery_soc_ = data[9].as<float>();
                    
                    // Battery power: Solax API convention: +charge, -discharge
                    // Our convention: Positive = charge, Negative = discharge
                    // No inversion needed - conventions match!
                    battery_power_ = data[10].as<float>();
                    
                    has_error_ = false;
                    consecutive_failures_ = 0;
                    // Serial.printf("[Solax HTTP] PV: %.1f, Grid: %.1f, SOC: %.1f\n", pv_power_, grid_power_, battery_soc_);
                } else {
                    Serial.println("[Solax HTTP] JSON response is missing 'Data' field.");
                    has_error_ = true;
                    consecutive_failures_++;
                }
            } else {
                Serial.printf("[Solax HTTP] JSON deserialization failed: %s\n", error.c_str());
                has_error_ = true;
                consecutive_failures_++;
            }
        } else {
            Serial.printf("[Solax HTTP] Request failed, error: %d\n", httpCode);
            has_error_ = true;
            consecutive_failures_++;
        }
        
        http.end();
    }

    String ip_;
    String username_;
    String password_;
    WiFiClient wifi_client_;
    
    float pv_power_ = 0;
    float grid_power_ = 0;
    float battery_soc_ = 0;
    float battery_power_ = 0;
    bool has_error_ = false;
    uint8_t consecutive_failures_ = 0;
    
    uint32_t last_poll_ = 0;
};

#endif // SOLAX_HTTP_SOURCE_H
