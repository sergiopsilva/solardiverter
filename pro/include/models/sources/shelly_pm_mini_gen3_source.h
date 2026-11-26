#pragma once
/**
 * @file shelly_pm_mini_gen3_source.h
 * @brief Shelly PM Mini Gen3 single-phase power meter
 *
 * Uses Gen3 RPC API: GET /rpc/PM1.GetStatus?id=0
 * Response contains "pm1:0" object with "apower" (active power, W).
 * Positive values = consuming / importing, negative = exporting to grid.
 *
 * Example response (PM1.GetStatus returns a FLAT object, apower at root):
 * {
 *   "id": 0,
 *   "voltage": 230.1,
 *   "current": 0.54,
 *   "apower": 123.4,
 *   "pf": 0.92,
 *   "freq": 50.0,
 *   "aenergy": { "total": 15234.5, ... }
 * }
 * NOTE: "pm1:0" as a nested key only appears in Shelly.GetStatus (aggregated response).
 */

#include "models/energy_source.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

class ShellyPmMiniGen3Source : public EnergySource {
public:
    /**
     * @param ip     IP address of the Shelly PM Mini Gen3
     * @param pv_mode  When true, reports power as PV production instead of grid
     */
    explicit ShellyPmMiniGen3Source(const String& ip, bool pv_mode = false)
        : ip_(ip), pv_mode_(pv_mode), lastPoll_(0) {
        endpoint_ = "http://" + ip_ + "/rpc/PM1.GetStatus?id=0";
    }

    void begin() override {
        Serial.printf("[ShellyPMmini] Init at %s\n", ip_.c_str());
        loop();
    }

    void loop() override {
        // Back-off on repeated failures; otherwise poll every second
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
            Serial.printf("[ShellyPMmini] HTTP %d\n", httpCode);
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
        DeserializationError err = deserializeJson(doc, payload);
        if (err) {
            Serial.printf("[ShellyPMmini] JSON error: %s\n", err.c_str());
            online_ = false;
            consecutive_failures_++;
            return;
        }

        // apower — active power in watts (flat root field in PM1.GetStatus response)
        JsonVariant ap = doc["apower"];
        if (ap.isNull()) {
            Serial.println("[ShellyPMmini] No apower in response");
            online_ = false;
            consecutive_failures_++;
            return;
        }

        power_ = ap.as<float>();
        voltage_ = doc["voltage"] | 0.0f;
        online_ = true;
        consecutive_failures_ = 0;
        last_update_ms_ = millis();

        Serial.printf("[ShellyPMmini] Power: %.1f W (%.0f V)\n", power_, voltage_);
    }

    // ---- EnergySource interface ------------------------------------------------

    float getGridPower() const override {
        if (pv_mode_) return 0.0f;
        return power_;
    }

    float getPvPower() const override {
        // usa fabsf: produção PV é exportação → apower pode ser negativo conforme orientação do CT
        if (pv_mode_) return fabsf(power_);
        return 0.0f;
    }

    float getBatterySOC()   const override { return 0.0f; }
    float getBatteryPower() const override { return 0.0f; }
    float getMaxBatteryChargePowerW() const override { return 0.0f; }

    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power   = !pv_mode_,
            .has_pv_power       = pv_mode_,
            .has_soc            = false,
            .has_ess_power      = false,
            .has_max_charge_power = false
        };
    }

    const char* getName() const override {
        return pv_mode_ ? "Shelly PM Mini Gen3 PV" : "Shelly PM Mini Gen3";
    }

    bool hasError()  const override { return !online_; }
    bool isOnline()  override       { return online_; }
    uint32_t getLastUpdateMs() const override { return last_update_ms_; }
    uint8_t  getConsecutiveFailures() const override { return consecutive_failures_; }

    // Voltage accessor for diagnostics
    float getVoltage() const { return voltage_; }

private:
    String ip_;
    String endpoint_;
    bool   pv_mode_;
    unsigned long lastPoll_;

    float    power_           = 0.0f;
    float    voltage_         = 0.0f;
    bool     online_          = false;
    uint32_t last_update_ms_  = 0;
    uint8_t  consecutive_failures_ = 0;
};
