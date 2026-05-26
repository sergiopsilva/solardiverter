#pragma once
/**
 * @file shelly_gen3_http_source.h
 * @brief Shelly EM Gen3 energy source (2-clamp meter)
 * 
 * Uses Gen3 API: GET /rpc/Shelly.GetStatus
 * Response contains "em1:0" and "em1:1" objects with act_power per clamp.
 * gridPower = em1:0.act_power + em1:1.act_power
 * 
 * Example response:
 * {
 *   "em1:0": {
 *     "id": 0,
 *     "voltage": 238.7,
 *     "current": 1.56,
 *     "act_power": 12.7,
 *     "aprt_power": 373.8,
 *     "pf": 0.5,
 *     "freq": 50
 *   },
 *   "em1:1": {
 *     "id": 1,
 *     "voltage": 238.7,
 *     "current": 0,
 *     "act_power": 0,
 *     ...
 *   },
 *   ...
 * }
 */

#include "models/energy_source.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

class ShellyGen3HttpSource : public EnergySource {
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
    ShellyGen3HttpSource(const String& ip) 
        : ip_(ip), lastPoll_(0) {
        endpoint_ = "http://" + ip_ + "/rpc/Shelly.GetStatus";
    }

    void begin() override {
        Serial.printf("[ShellyGen3] Init: %s\n", ip_.c_str());
        loop();
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 1000;
        if (millis() - lastPoll_ < interval) return;
        lastPoll_ = millis();

        WiFiClient client;
        client.setTimeout(2000);
        HTTPClient http;
        http.setTimeout(2000);
        
        if (!http.begin(client, endpoint_)) {
            online_ = false;
            consecutive_failures_++;
            client.stop();
            return;
        }
        
        int httpCode = http.GET();
        if (httpCode != HTTP_CODE_OK) {
            Serial.printf("[ShellyGen3] HTTP Error: %d\n", httpCode);
            http.end();
            client.stop();
            online_ = false;
            consecutive_failures_++;
            return;
        }

        String payload = http.getString();
        http.end();
        client.stop();

        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, payload);
        if (error) {
            Serial.printf("[ShellyGen3] JSON Error: %s\n", error.c_str());
            online_ = false;
            consecutive_failures_++;
            return;
        }

        // Shelly EM Gen3 uses em1:0 / em1:1 keys (two independent clamps)
        // USER CONFIG: em1:0 = Grid (rede), em1:1 = PV (solar production)
        // Each object has "act_power" (not "total_act_power")
        JsonObject em0 = doc["em1:0"];
        if (em0.isNull()) {
            Serial.println("[ShellyGen3] No em1:0 object in response");
            online_ = false;
            consecutive_failures_++;
            return;
        }

        if (em0["act_power"].is<float>()) {
            // em1:0 = Grid power (negative = export, positive = import)
            gridPower_ = em0["act_power"].as<float>();
            voltage_ = em0["voltage"].as<float>();
            
            // em1:1 = PV power (solar production)
            JsonObject em1 = doc["em1:1"];
            pvPower_ = (!em1.isNull() && em1["act_power"].is<float>()) ? em1["act_power"].as<float>() : 0.0f;
            
            // Store for phase getters (legacy compatibility)
            phaseA_ = gridPower_;  // Grid
            phaseB_ = pvPower_;    // PV
            phaseC_ = 0.0f;
            
            online_ = true;
            consecutive_failures_ = 0;
            Serial.printf("[ShellyGen3] Grid: %.1f W, PV: %.1f W\n", 
                          gridPower_, pvPower_);
        } else {
            online_ = false;
            consecutive_failures_++;
        }
    }

    float getPvPower() const override { return pvPower_; }
    float getGridPower() const override { return gridPower_; }
    float getBatterySOC() const override { return 0; }
    float getBatteryPower() const override { return 0; }
    
    const char* getName() const override { return "Shelly EM Gen3"; }

    bool hasError() const override { return !online_; }
    bool isOnline() override { return online_; }

    // Additional getters
    float getVoltage() const { return voltage_; }
    float getPhaseA() const { return phaseA_; }
    float getPhaseB() const { return phaseB_; }
    float getPhaseC() const { return phaseC_; }

private:
    String ip_;
    String endpoint_;
    unsigned long lastPoll_;
    
    float gridPower_ = 0;  // em1:0 - Grid power
    float pvPower_ = 0;    // em1:1 - PV/Solar power
    float voltage_ = 0;
    float phaseA_ = 0;     // Legacy: stores grid
    float phaseB_ = 0;     // Legacy: stores PV
    float phaseC_ = 0;
    bool online_ = false;
    uint8_t consecutive_failures_ = 0;
};

