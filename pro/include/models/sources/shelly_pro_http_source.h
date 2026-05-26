#pragma once
/**
 * @file shelly_pro_http_source.h
 * @brief Shelly Pro 3EM / Pro EM 50 (Gen2 API) energy source
 * 
 * Uses Gen2 RPC API: GET /rpc/EM.GetStatus?id=0
 * Response: {"total_act_power": 2484.782, "a_act_power": 951.2, "b_act_power": -951.1, ...}
 * Negative total_act_power = exporting to grid
 */

#include "models/energy_source.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

class ShellyProHttpSource : public EnergySource {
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
public:
    ShellyProHttpSource(const String& ip) : ip_(ip), lastPoll_(0) {
        endpoint_ = "http://" + ip_ + "/rpc/EM.GetStatus?id=0";
    }

    void begin() override {
        loop();
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 1000;
        if (millis() - lastPoll_ < interval) return; // Rate limit
        lastPoll_ = millis();

        HTTPClient http;
        WiFiClient client;
        client.setTimeout(2000);
        http.setTimeout(2000);
        http.begin(client, endpoint_);
        
        int httpCode = http.GET();
        if (httpCode != HTTP_CODE_OK) {
            http.end();
            client.stop();
            online_ = false;
            consecutive_failures_++;
            return;
        }

        String payload = http.getString();
        http.end();
        client.stop();

        // Parse JSON response
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, payload);
        if (error) {
            online_ = false;
            consecutive_failures_++;
            return;
        }

        // Gen2 API returns total_act_power in Watts
        // Negative = export, Positive = import
        if (doc["total_act_power"].is<float>()) {
            gridPower_ = doc["total_act_power"].as<float>();
            
            // Individual phase powers (for 3-phase meters)
            if (doc["a_act_power"].is<float>()) {
                phaseA_ = doc["a_act_power"].as<float>();
            }
            if (doc["b_act_power"].is<float>()) {
                phaseB_ = doc["b_act_power"].as<float>();
            }
            if (doc["c_act_power"].is<float>()) {
                phaseC_ = doc["c_act_power"].as<float>();
            }
            
            online_ = true;
            consecutive_failures_ = 0;
            return;
        }
        
        online_ = false;
        consecutive_failures_++;
    }

    float getPvPower() const override {
        return 0; // Meter only, no solar reading
    }

    float getGridPower() const override {
        return gridPower_;
    }

    float getBatterySOC() const override {
        return 0; // No battery
    }

    float getBatteryPower() const override {
        return 0; // No battery
    }

    const char* getName() const override {
        return "Shelly Pro 3EM";
    }

    bool hasError() const override {
        return !online_;
    }

    bool isOnline() override {
        return online_;
    }

private:
    String ip_;
    String endpoint_;
    unsigned long lastPoll_;
    bool online_ = false;
    uint8_t consecutive_failures_ = 0;
    
    float gridPower_ = 0;    // Total active power (W)
    float phaseA_ = 0;       // Phase A power (W)
    float phaseB_ = 0;       // Phase B power (W)
    float phaseC_ = 0;       // Phase C power (W)
};
