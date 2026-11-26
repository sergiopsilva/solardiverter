#ifndef SOLPLANET_HTTP_SOURCE_H
#define SOLPLANET_HTTP_SOURCE_H

#include "models/energy_source.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include "logger.h"

// ─────────────────────────────────────────────────────────────────────────────
// Solplanet / AISWEI — WiFi dongle (ESP32), API JSON local SEM autenticação
//
//   Firmware antigo : HTTP  porta 8484
//   Firmware novo   : HTTPS porta 443 (certificado auto-assinado)
//
// Endpoints (CGI):
//   getdev.cgi?device=2               → lista de inversores ({num, inv:[{isn,...}]})
//   getdevdata.cgi?device=2&sn=<SN>   → dados do inversor ("pac" = potência AC W)
//   getdevdata.cgi?device=3           → contador/rede ("pac": +importa, −exporta)
//   getdevdata.cgi?device=4&sn=<SN>   → bateria ("soc" %, "pb" W, +carga)
//
// ATENÇÃO: o dongle é extremamente frágil (ESP32 limitado). Tolera ~1 pedido por
// 5 segundos; martelar pedidos pode bloqueá-lo durante minutos. Este source faz
// exactamente UM pedido por ciclo (5 s) e roda os 4 endpoints em sequência.
// ─────────────────────────────────────────────────────────────────────────────

class SolplanetHttpSource : public EnergySource {
public:
    explicit SolplanetHttpSource(const char* ip, uint16_t port = 0)
        : ip_(ip), mode_((port == 443) ? MODE_HTTPS : MODE_HTTP) {}

    void begin() override {
        LOGI("SOLPLANET", "Init WiFi dongle %s (auto-detect 8484 HTTP / 443 HTTPS)", ip_.c_str());
    }

    void loop() override {
        // Poll fixo de 5 s — nunca mais rápido (dongle frágil)
        if (millis() - last_poll_ < POLL_MS) return;
        last_poll_ = millis();

        switch (step_) {
            case STEP_INFO:
                fetchInfo();
                step_ = STEP_INVERTER;
                break;
            case STEP_INVERTER:
                if (inverter_sn_.isEmpty()) { step_ = STEP_METER; break; }
                fetchInverter();
                step_ = STEP_METER;
                break;
            case STEP_METER:
                fetchMeter();
                step_ = battery_supported_ ? STEP_BATTERY : STEP_INFO;
                break;
            case STEP_BATTERY:
                if (inverter_sn_.isEmpty()) { step_ = STEP_INFO; break; }
                fetchBattery();
                step_ = STEP_INFO;
                break;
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
            .has_soc = battery_supported_,
            .has_ess_power = battery_supported_,
            .has_max_charge_power = false
        };
    }
    const char* getName() const override { return "Solplanet WiFi Dongle"; }
    bool hasError() const override { return consecutive_failures_ >= 3; }
    bool isOnline() override { return consecutive_failures_ < 3; }
    uint8_t getConsecutiveFailures() const override { return consecutive_failures_; }
    uint32_t getLastUpdateMs() const override { return last_update_ms_; }

private:
    static constexpr uint32_t POLL_MS = 5000;

    enum Mode { MODE_HTTP, MODE_HTTPS };
    enum Step { STEP_INFO, STEP_INVERTER, STEP_METER, STEP_BATTERY };

    // Porta efectiva: a API do dongle está sempre em 8484 (HTTP) ou 443 (HTTPS)
    uint16_t effectivePort() const { return mode_ == MODE_HTTP ? 8484 : 443; }

    // Um pedido HTTP(S) e parse JSON. true = dongle respondeu com JSON válido.
    bool httpGetJson(const String& path, JsonDocument& doc) {
        String url;
        int httpCode = -1;

        if (mode_ == MODE_HTTP) {
            WiFiClient client;
            client.setTimeout(2500);
            HTTPClient http;
            http.setTimeout(2500);
            url = "http://" + ip_ + ":" + String(effectivePort()) + "/" + path;
            if (!http.begin(client, url)) { client.stop(); return false; }
            httpCode = http.GET();
            bool ok = false;
            if (httpCode == HTTP_CODE_OK) {
                DeserializationError err = deserializeJson(doc, http.getStream());
                ok = !err;
            }
            http.end();
            client.stop();
            return ok;
        } else {
            WiFiClientSecure client;
            client.setInsecure();  // certificado auto-assinado do dongle
            client.setTimeout(2500);
            HTTPClient http;
            http.setTimeout(2500);
            url = "https://" + ip_ + ":" + String(effectivePort()) + "/" + path;
            if (!http.begin(client, url)) { client.stop(); return false; }
            httpCode = http.GET();
            bool ok = false;
            if (httpCode == HTTP_CODE_OK) {
                DeserializationError err = deserializeJson(doc, http.getStream());
                ok = !err;
            }
            http.end();
            client.stop();
            return ok;
        }
    }

    void markSuccess() {
        consecutive_failures_ = 0;
        last_update_ms_ = millis();
    }

    void markFailure() {
        if (consecutive_failures_ < 255) consecutive_failures_++;
        // Auto-detect: após 3 falhas seguidas, troca HTTP 8484 ⇄ HTTPS 443
        if (consecutive_failures_ >= 3) {
            mode_ = (mode_ == MODE_HTTP) ? MODE_HTTPS : MODE_HTTP;
            LOGW("SOLPLANET", "Dongle falhou %d vezes — mudar para %s",
                 consecutive_failures_, mode_ == MODE_HTTP ? "HTTP:8484" : "HTTPS:443");
            consecutive_failures_ = 0;
        }
    }

    void fetchInfo() {
        JsonDocument doc;
        if (!httpGetJson("getdev.cgi?device=2", doc)) { markFailure(); return; }
        if (!doc["inv"].is<JsonArray>() || doc["inv"].size() == 0) {
            // Dongle respondeu mas sem inversor (ex: ainda a arrancar)
            markFailure();
            return;
        }
        JsonObject inv0 = doc["inv"][0];
        inverter_sn_ = inv0["isn"].as<String>();
        int mty = inv0["mty"] | -1;
        battery_supported_ = ((mty >= 11 && mty <= 20) || inverter_sn_.startsWith("BE"));
        LOGI("SOLPLANET", "Inversor %s (mty=%d, bateria=%d)", inverter_sn_.c_str(), mty, battery_supported_);
        markSuccess();
    }

    void fetchInverter() {
        JsonDocument doc;
        if (!httpGetJson("getdevdata.cgi?device=2&sn=" + inverter_sn_, doc)) { markFailure(); return; }
        if (!doc["pac"].isNull()) {
            pv_power_ = doc["pac"].as<float>();
            LOGI("SOLPLANET", "PV pac=%.0fW", pv_power_);
        }
        markSuccess();
    }

    void fetchMeter() {
        JsonDocument doc;
        if (!httpGetJson("getdevdata.cgi?device=3", doc)) { markFailure(); return; }
        if (!doc["pac"].isNull()) {
            grid_power_ = doc["pac"].as<float>();  // +importa, −exporta
            LOGI("SOLPLANET", "Rede pac=%.0fW", grid_power_);
        }
        markSuccess();
    }

    void fetchBattery() {
        JsonDocument doc;
        if (!httpGetJson("getdevdata.cgi?device=4&sn=" + inverter_sn_, doc)) { markFailure(); return; }
        if (!doc["soc"].isNull()) {
            battery_soc_ = doc["soc"].as<float>();
            if (battery_soc_ > 100.0f) battery_soc_ = 100.0f;
            if (battery_soc_ < 0.0f) battery_soc_ = 0.0f;
        }
        if (!doc["pb"].isNull()) {
            battery_power_ = doc["pb"].as<float>();  // +carga, −descarga
        }
        LOGI("SOLPLANET", "Bateria soc=%.0f%% pb=%.0fW", battery_soc_, battery_power_);
        markSuccess();
    }

    String ip_;
    Mode mode_ = MODE_HTTP;
    Step step_ = STEP_INFO;

    String inverter_sn_;
    bool battery_supported_ = false;

    float pv_power_ = 0.0f;
    float grid_power_ = 0.0f;
    float battery_soc_ = 0.0f;
    float battery_power_ = 0.0f;

    uint32_t last_poll_ = 0;
    uint32_t last_update_ms_ = 0;
    uint8_t consecutive_failures_ = 0;
};

#endif
