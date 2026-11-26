#ifndef ZENDURE_HTTP_SOURCE_H
#define ZENDURE_HTTP_SOURCE_H

#include "models/energy_source.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "logger.h"

// ─────────────────────────────────────────────────────────────────────────────
// Zendure SolarFlow — API HTTP local (sem cloud)
//
//   GET http://<ip>:80/properties/report   → snapshot completo de propriedades
//
// Campos usados:
//   properties.electricLevel    → SOC (%)
//   properties.packInputPower   → potência a entrar no pack (carga, W)
//   properties.outputPackPower  → potência a sair do pack (descarga, W)
//   (fallback) packData[0].socLevel → SOC por pack (%)
//
// Potência da bateria (convenção SolarDiverter: +carga / −descarga):
//   battery_power = packInputPower − outputPackPower
//
// REQUISITOS:
//   - HEMS desativado na app Zendure (senão o smart-matching sobrepõe consignas)
//   - Dispositivo acessível na LAN (WiFi); porta 80 por omissão
//
// Referência (factos de protocolo apenas, sem código): ffunes/Omnibattery (GPL)
//   GET /properties/report, POST /properties/write, propriedades acima.
// ─────────────────────────────────────────────────────────────────────────────

class ZendureHttpSource : public EnergySource {
public:
    explicit ZendureHttpSource(const char* ip, uint16_t port = 80, bool invert_sign = false)
        : ip_(ip), port_(port > 0 ? port : 80), invert_sign_(invert_sign) {}

    void begin() override {
        LOGI("ZENDURE", "Init: %s:%d (GET /properties/report)", ip_.c_str(), port_);
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 5000;
        if (millis() - last_poll_ < interval) return;
        last_poll_ = millis();
        poll();
    }

    float getPvPower() const override { return 0.0f; }
    float getGridPower() const override { return 0.0f; }
    float getBatterySOC() const override { return battery_soc_; }
    float getBatteryPower() const override { return battery_power_; }
    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power  = false,
            .has_pv_power      = false,
            .has_soc           = true,
            .has_ess_power     = true,
            .has_max_charge_power = false
        };
    }
    const char* getName() const override { return "Zendure SolarFlow (HTTP)"; }
    bool hasError() const override { return has_error_; }
    bool isOnline() override { return !has_error_; }
    uint8_t getConsecutiveFailures() const override { return consecutive_failures_; }
    uint32_t getLastUpdateMs() const override { return last_update_ms_; }

private:
    String   ip_;
    uint16_t port_;
    bool     invert_sign_;

    float    battery_soc_   = 0.0f;
    float    battery_power_ = 0.0f;
    bool     has_error_     = true;

    uint32_t last_poll_      = 0;
    uint32_t last_update_ms_ = 0;
    uint8_t  consecutive_failures_ = 0;

    // -----------------------------------------------------------------------
    void poll() {
        WiFiClient client;
        client.setTimeout(2500);
        HTTPClient http;
        http.setTimeout(2500);
        String url = "http://" + ip_ + ":" + String(port_) + "/properties/report";
        if (!http.begin(client, url)) {
            client.stop();
            LOGW("ZENDURE", "HTTP begin failed %s", url.c_str());
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }
        int httpCode = http.GET();
        if (httpCode != HTTP_CODE_OK) {
            http.end();
            client.stop();
            LOGW("ZENDURE", "HTTP %d on %s (%d failures)", httpCode, url.c_str(),
                 consecutive_failures_ + 1);
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, http.getStream());
        http.end();
        client.stop();
        if (err) {
            LOGW("ZENDURE", "JSON parse failed: %s", err.c_str());
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        JsonObject props = doc["properties"];
        if (props.isNull()) {
            LOGW("ZENDURE", "Missing 'properties' in report");
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        // SOC: electricLevel (%), fallback packData[0].socLevel
        float soc = NAN;
        if (!props["electricLevel"].isNull()) {
            soc = props["electricLevel"].as<float>();
        } else if (doc["packData"].is<JsonArray>() && doc["packData"].size() > 0 &&
                   !doc["packData"][0]["socLevel"].isNull()) {
            soc = doc["packData"][0]["socLevel"].as<float>();
        }
        if (!isnan(soc)) {
            if (soc > 100.0f) soc = 100.0f;
            if (soc < 0.0f)   soc = 0.0f;
            battery_soc_ = soc;
        }

        // Potência: +carga / −descarga (packInputPower − outputPackPower)
        float p_in  = props["packInputPower"]  | 0.0f;
        float p_out = props["outputPackPower"] | 0.0f;
        battery_power_ = p_in - p_out;
        if (invert_sign_) battery_power_ = -battery_power_;

        has_error_ = false;
        consecutive_failures_ = 0;
        last_update_ms_ = millis();

        LOGI("ZENDURE", "SOC=%.0f%% Power=%.0fW", battery_soc_, battery_power_);
    }
};

#endif // ZENDURE_HTTP_SOURCE_H
