#ifndef ENPHASE_ENVOY_HTTP_SOURCE_H
#define ENPHASE_ENVOY_HTTP_SOURCE_H

#include "models/energy_source.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <ArduinoJson.h>
#include <base64.h>

/**
 * Enphase Envoy HTTP Source
 * 
 * Supports both pre-V7 (digest auth with installer password) and V7+ (token auth)
 * 
 * Endpoints:
 * - /production.json?details=1 (pre-V7 with digest auth)
 * - /api/v1/production (V7+ with JWT token)
 * 
 * For pre-V7: Password can be generated from serial number at:
 * https://blahnana.com/passwordcalc.html
 * 
 * For V7+: Token must be obtained from Enphase portal
 * 
 * Phase selection (for 3-phase systems):
 * - gridPhase 0: Combined all phases
 * - gridPhase 1: Phase A (default)
 * - gridPhase 2: Phase B
 * - gridPhase 3: Phase C
 */
class EnphaseEnvoyHttpSource : public EnergySource {
public:
    // Constructor for pre-V7 (password auth)
    EnphaseEnvoyHttpSource(const char* ip, const char* password = "", uint8_t phase = 1, bool use_token = false)
        : ip_(ip), password_(password), phase_(phase), use_token_(use_token) {}

    void begin() override {
        Serial.printf("[Source] Enphase Envoy initialized at %s (phase: %d, token: %s)\n", 
                      ip_.c_str(), phase_, use_token_ ? "yes" : "no");
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 3000;
        if (millis() - last_poll_ > interval) { // Poll every 3 seconds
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
            .has_soc = has_battery_,
            .has_ess_power = has_battery_,
            .has_max_charge_power = false
        };
    }
    
    const char* getName() const override { return use_token_ ? "Enphase Envoy V7" : "Enphase Envoy"; }
    bool hasError() const override { return has_error_; }
    bool isOnline() override { return !has_error_; }

private:
    void poll() {
        HTTPClient http;
        WiFiClient client;
        
        // Pre-V7: /production.json?details=1
        // V7+: Can use same endpoint but with Bearer token
        String url = "http://" + ip_ + "/production.json?details=1";
        
        http.setTimeout(1500);
        http.begin(client, url);
        
        // Authentication
        if (use_token_ && password_.length() > 0) {
            // V7+: Bearer token auth
            http.addHeader("Authorization", "Bearer " + password_);
        } else if (password_.length() > 0) {
            // Pre-V7: Digest auth (using basic as fallback - server may redirect)
            // Note: ESP32 HTTPClient supports basic auth, digest is more complex
            // For digest auth, we use installer:password
            http.setAuthorization("installer", password_.c_str());
        }
        
        int httpCode = http.GET();
        
        // Handle 401 Unauthorized - might need digest auth
        if (httpCode == HTTP_CODE_UNAUTHORIZED && !use_token_) {
            // Try with envoy username
            http.end();
            http.begin(client, url);
            http.setAuthorization("envoy", password_.c_str());
            httpCode = http.GET();
        }
        
        if (httpCode == HTTP_CODE_OK) {
            String payload = http.getString();
            parseResponse(payload);
        } else {
            Serial.printf("[Enphase] HTTP error: %d\n", httpCode);
            has_error_ = true;
            consecutive_failures_++;
        }
        http.end();
    }
    
    void parseResponse(const String& payload) {
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, payload);
        
        if (error) {
            Serial.printf("[Enphase] JSON parse error: %s\n", error.c_str());
            has_error_ = true;
            consecutive_failures_++;
            return;
        }
        
        has_error_ = false;
        consecutive_failures_ = 0;
        
        // Parse production (PV power)
        JsonArray production = doc["production"];
        for (JsonObject prod : production) {
            const char* type = prod["type"];
            if (strcmp(type, "inverters") == 0) {
                // Total PV production from all inverters
                pv_power_ = prod["wNow"].as<float>();
            }
        }
        
        // Parse consumption and net consumption (grid power)
        JsonArray consumption = doc["consumption"];
        for (JsonObject cons : consumption) {
            const char* measureType = cons["measurementType"];
            
            if (measureType && strcmp(measureType, "net-consumption") == 0) {
                // Net consumption = grid import/export
                // Positive = importing from grid
                // Negative = exporting to grid
                if (phase_ == 0) {
                    // Combined all phases
                    grid_power_ = cons["wNow"].as<float>();
                } else {
                    // Specific phase (1=A, 2=B, 3=C)
                    // Check if phase data exists
                    JsonArray lines = cons["lines"];
                    if (lines && phase_ <= lines.size()) {
                        grid_power_ = lines[phase_ - 1]["wNow"].as<float>();
                    } else {
                        // Fallback to total
                        grid_power_ = cons["wNow"].as<float>();
                    }
                }
            }
        }
        
        // Parse storage (battery) if present
        JsonArray storage = doc["storage"];
        if (storage.size() > 0) {
            has_battery_ = true;
            for (JsonObject stor : storage) {
                const char* type = stor["type"];
                if (strcmp(type, "acb") == 0) {
                    battery_power_ = stor["wNow"].as<float>();
                    battery_soc_ = stor["percentFull"].as<float>();
                }
            }
        } else {
            has_battery_ = false;
            battery_power_ = 0;
            battery_soc_ = 0;
        }
    }

    String ip_;
    String password_;  // Installer password (pre-V7) or JWT token (V7+)
    uint8_t phase_;    // 0=all, 1=A, 2=B, 3=C
    bool use_token_;   // true for V7+, false for pre-V7
    
    float pv_power_ = 0;
    float grid_power_ = 0;
    float battery_soc_ = 0;
    float battery_power_ = 0;
    bool has_battery_ = false;
    bool has_error_ = true;
    uint32_t last_poll_ = 0;
    uint8_t consecutive_failures_ = 0;
};

#endif
