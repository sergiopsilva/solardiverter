#ifndef FRONIUS_HTTP_SOURCE_H
#define FRONIUS_HTTP_SOURCE_H

#include "models/energy_source.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <ArduinoJson.h>

class FroniusHttpSource : public EnergySource {
public:
    FroniusHttpSource(const char* ip) : ip_(ip) {}

    void begin() override {
        Serial.printf("[Source] Fronius HTTP initialized at %s\n", ip_.c_str());
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 5000;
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
    const char* getName() const override { return "Fronius HTTP"; }
    bool hasError() const override { return consecutive_failures_ >= 3; }
    bool isOnline() override { return consecutive_failures_ < 3; }

private:
    void poll() {
        HTTPClient http;
        WiFiClient client;
        client.setTimeout(2000);
        String url = "http://" + ip_ + "/solar_api/v1/GetPowerFlowRealtimeData.fcgi";
        http.setTimeout(2000);
        http.begin(client, url);
        int httpCode = http.GET();
        if (httpCode == HTTP_CODE_OK) {
            JsonDocument doc;
            deserializeJson(doc, http.getString());
            JsonObject site = doc["Body"]["Data"]["Site"];
            pv_power_ = site["P_PV"] | 0.0f;
            grid_power_ = site["P_Grid"] | 0.0f;
            consecutive_failures_ = 0;
        } else {
            consecutive_failures_++;
        }
        http.end();
        client.stop();
    }

    String ip_;
    float pv_power_ = 0;
    float grid_power_ = 0;
    uint32_t last_poll_ = 0;
    uint8_t consecutive_failures_ = 0;
};

#endif
