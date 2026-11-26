#pragma once
/**
 * @file shelly_pro_http_source.h
 * @brief Shelly Pro 3EM / Pro EM 50 (Gen2/Gen3 API) energy source
 * 
 * Uses Gen2/Gen3 RPC API: GET /rpc/Shelly.GetStatus
 * Supports two hardware variants automatically:
 *   Format A (EM component):  em:0  → a_act_power / b_act_power / c_act_power
 *   Format B (EM1 components): em1:0 / em1:1 / em1:2 → act_power
 * Negative power = exporting to grid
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
        endpoint_ = "http://" + ip_ + "/rpc/Shelly.GetStatus";
    }

    void begin() override {
        loop();
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 60000 : 20000;
        if (millis() - lastPoll_ < interval) return; // Rate limit
        lastPoll_ = millis();

        HTTPClient http;
        http.setTimeout(1500);
        http.begin(endpoint_);
        
        int httpCode = http.GET();
        if (httpCode != HTTP_CODE_OK) {
            http.end();
            online_ = false;
            consecutive_failures_++;
            return;
        }

        String payload = http.getString();
        http.end();

        // Parse JSON response
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, payload);
        if (error) {
            online_ = false;
            consecutive_failures_++;
            return;
        }

        // --- Format A: EM component (classic Shelly Pro 3EM) ---
        // "em:0": {"a_act_power":X, "b_act_power":Y, "c_act_power":Z, "total_act_power":T}
        JsonVariant vtotal = doc["em:0"]["total_act_power"];
        if (!vtotal.isNull()) {
            gridPower_ = vtotal.as<float>();
            JsonVariant va = doc["em:0"]["a_act_power"];
            JsonVariant vb = doc["em:0"]["b_act_power"];
            JsonVariant vc = doc["em:0"]["c_act_power"];
            if (!va.isNull()) phaseA_ = va.as<float>();
            if (!vb.isNull()) phaseB_ = vb.as<float>();
            if (!vc.isNull()) phaseC_ = vc.as<float>();
            online_ = true;
            consecutive_failures_ = 0;
            return;
        }

        // --- Format B: EM1 components (Shelly Pro 3EM EM1 variant) ---
        // "em1:0":{"act_power":X}, "em1:1":{...}, "em1:2":{...}
        JsonVariant v0 = doc["em1:0"]["act_power"];
        JsonVariant v1 = doc["em1:1"]["act_power"];
        JsonVariant v2 = doc["em1:2"]["act_power"];
        if (!v0.isNull()) {
            phaseA_ = v0.as<float>();
            phaseB_ = v1.isNull() ? 0.0f : v1.as<float>();
            phaseC_ = v2.isNull() ? 0.0f : v2.as<float>();
            gridPower_ = phaseA_ + phaseB_ + phaseC_;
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
