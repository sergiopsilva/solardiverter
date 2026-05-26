#ifndef SMA_WEBCONNECT_HTTP_SOURCE_H
#define SMA_WEBCONNECT_HTTP_SOURCE_H

#include "models/energy_source.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <ArduinoJson.h>

/**
 * @brief SMA WebConnect HTTP source — Sunny Boy / Tripower (string inverters)
 *
 * Reads live data from the SMA WebConnect built-in web server (port 9080 by default).
 * No authentication required on most residential models.
 *
 * Endpoint: GET http://IP:PORT/dyn/getDashValues.json
 *
 * Confirmed working OIDs (Sunny Boy 2.5 / 3.6):
 *   6100_40263F00 = AC power output (W) — PV power injected
 *   6400_00260100 = Total energy yield (Wh)
 *   6800_00832A00 = Nominal power (W)
 *
 * LIMITATION: Sunny Boy string inverters have NO built-in grid meter.
 * Grid power registers (6100_00543100, 6100_40463600) always return null.
 * A separate grid meter (Shelly, SDM120, EasyHAN, etc.) is required for
 * full energy management (import/export readings).
 *
 * JSON structure:
 *   { "result": { "<SERIAL>": { "<OID>": { "1": [{ "val": <VALUE> }] } } } }
 * The serial number is dynamic — parsed from the first key under "result".
 */
class SMAWebConnectHttpSource : public EnergySource {
public:
    SMAWebConnectHttpSource(const char* ip, uint16_t port = 9080,
                            const char* username = "", const char* password = "")
        : ip_(ip), port_(port), username_(username), password_(password) {}

    void begin() override {
        Serial.printf("[SMA-WC] Initialized at %s:%d (auth=%s)\n",
                      ip_.c_str(), port_, password_.length() > 0 ? "yes" : "no");
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 5000;
        if (millis() - last_poll_ > interval) {
            poll();
            last_poll_ = millis();
        }
    }

    float getPvPower()   const override { return pv_power_; }
    float getGridPower() const override { return 0.0f; }  // No grid meter on string inverters
    float getBatterySOC()   const override { return 0.0f; }
    float getBatteryPower() const override { return 0.0f; }
    float getMaxBatteryChargePowerW() const override { return 0.0f; }

    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power  = false,  // No grid meter — cannot measure import/export
            .has_pv_power      = true,
            .has_soc           = false,
            .has_ess_power     = false,
            .has_max_charge_power = false
        };
    }

    const char* getName() const override { return "SMA WebConnect"; }
    bool hasError() const override { return consecutive_failures_ >= 3; }
    bool isOnline() override { return consecutive_failures_ < 3; }
    uint32_t getLastUpdateMs() const override { return last_update_; }

private:
    // Extract a numeric value from SMA OID: result[serial][oid]["1"][0]["val"]
    // Returns NAN if the key is absent or value is null/not a number.
    static float extractOidValue(JsonObject& device, const char* oid) {
        if (!device.containsKey(oid)) return NAN;
        JsonVariant v = device[oid]["1"][0]["val"];
        if (v.isNull() || !v.is<float>()) return NAN;
        return v.as<float>();
    }

    // Login WebConnect: POST /dyn/login.json {"right":"usr","pass":"..."} -> sid
    // right = "usr" (User) ou "istl" (Installer). Detectamos via username_.
    bool login() {
        if (password_.length() == 0) return true;  // Sem password — modo público

        HTTPClient http;
        WiFiClient client;
        String url = "http://" + ip_ + ":" + String(port_) + "/dyn/login.json";
        http.setTimeout(4000);
        http.begin(client, url);
        http.addHeader("Content-Type", "application/json");

        String right = "usr";
        String u = username_;
        u.toLowerCase();
        if (u == "istl" || u == "installer" || u == "instalador") right = "istl";

        String body = String("{\"right\":\"") + right + "\",\"pass\":\"" + password_ + "\"}";
        int code = http.POST(body);
        if (code != HTTP_CODE_OK) {
            Serial.printf("[SMA-WC] Login HTTP %d\n", code);
            http.end();
            return false;
        }

        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, http.getStream());
        http.end();
        if (err) {
            Serial.printf("[SMA-WC] Login JSON err: %s\n", err.c_str());
            return false;
        }

        const char* sid = doc["result"]["sid"] | (const char*)nullptr;
        if (!sid || !*sid) {
            // Pode ser {"err":503} (password errada) ou throttling
            int errCode = doc["err"] | 0;
            Serial.printf("[SMA-WC] Login falhou (err=%d). Verifique user/password.\n", errCode);
            return false;
        }
        sid_ = sid;
        Serial.printf("[SMA-WC] Login OK, sid=%s\n", sid_.c_str());
        return true;
    }

    void poll() {
        // Garante sessão válida
        if (password_.length() > 0 && sid_.length() == 0) {
            if (!login()) {
                if (consecutive_failures_ < 255) consecutive_failures_++;
                return;
            }
        }

        HTTPClient http;
        WiFiClient client;

        String url = "http://" + ip_ + ":" + String(port_) + "/dyn/getDashValues.json";
        if (sid_.length() > 0) url += "?sid=" + sid_;
        http.setTimeout(3000);
        http.begin(client, url);
        http.addHeader("Content-Type", "application/json");
        // POST com body vazio "{}" — endpoint aceita GET sem auth e POST com sid
        int code = (sid_.length() > 0) ? http.POST("{}") : http.GET();

        if (code == 401 || code == 403) {
            // Sessão expirou ou inválida — força novo login na próxima iteração
            Serial.printf("[SMA-WC] HTTP %d — sessão expirada, refazendo login\n", code);
            sid_ = "";
            http.end();
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }
        if (code != HTTP_CODE_OK) {
            Serial.printf("[SMA-WC] HTTP error %d from %s\n", code, url.c_str());
            if (consecutive_failures_ < 255) consecutive_failures_++;
            http.end();
            return;
        }

        // Allocate enough for SMA dashboard response (~2–4 KB typical)
        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, http.getStream());
        http.end();

        if (err) {
            Serial.printf("[SMA-WC] JSON parse error: %s\n", err.c_str());
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        // Erro aplicacional retornado pelo SMA (ex: sid inválido)
        if (doc["err"].is<int>()) {
            int errCode = doc["err"].as<int>();
            Serial.printf("[SMA-WC] App err=%d, refazendo login\n", errCode);
            sid_ = "";
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        // The serial number is the only key under "result" — iterate to find it
        JsonObject result = doc["result"].as<JsonObject>();
        bool parsed = false;
        for (JsonPair kv : result) {
            JsonObject device = kv.value().as<JsonObject>();

            // AC power output (PV injected) — primary value
            float ac_power = extractOidValue(device, "6100_40263F00");
            if (!isnan(ac_power)) {
                pv_power_ = ac_power;
                parsed = true;
                Serial.printf("[SMA-WC] PV AC = %.0f W\n", pv_power_);
            }

            break;  // Only one device per request
        }

        if (parsed) {
            consecutive_failures_ = 0;
            last_update_ = millis();
        } else {
            Serial.printf("[SMA-WC] No valid data in response\n");
            if (consecutive_failures_ < 255) consecutive_failures_++;
        }
    }

    String   ip_;
    uint16_t port_;
    String   username_;
    String   password_;
    String   sid_;
    float    pv_power_            = 0.0f;
    uint32_t last_poll_           = 0;
    uint32_t last_update_         = 0;
    uint8_t  consecutive_failures_ = 0;
};

#endif // SMA_WEBCONNECT_HTTP_SOURCE_H
