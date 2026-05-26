#ifndef SMA_WEBCONNECT_HTTP_SOURCE_H
#define SMA_WEBCONNECT_HTTP_SOURCE_H

#include "models/energy_source.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

/**
 * @brief SMA WebConnect HTTP source — Sunny Boy / Tripower (string inverters)
 *
 * Reads live data from the SMA WebConnect built-in web server (port 9080 by default).
 * Most modern firmware requires authentication — user must supply the WebConnect
 * password (User or Installer level). Username field selects the role:
 *   "installer" / "istl" / "instalador" → right="istl"
 *   anything else (including blank) → right="usr"
 *
 * Endpoint (modern firmware, confirmed Sunny Boy 2.5):
 *   POST /dyn/getValues.json?sid=<sid>
 *   Body: {"destDev":[],"keys":["<OID>", ...]}
 * Legacy fallback (older firmware):
 *   POST /dyn/getDashValues.json?sid=<sid>
 *
 * Confirmed working OIDs (Sunny Boy 2.5 / 3.6):
 *   6100_40263F00 = AC power output (W) — PV power injected
 *   6400_00260100 = Total energy yield (Wh)
 *   6800_00832A00 = Nominal power (W)
 *   6100_40666700 = DC PV power (W)
 *
 * Grid OIDs — only available if SMA Energy Meter / Sunny Home Manager is paired:
 *   6100_00543100 = Grid feed-in power (W, positive = exporting to grid)
 *   6100_40463600 = Grid draw power (W, positive = importing from grid)
 *   Net grid_power = grid_draw - grid_feedin (positive=import, negative=export)
 *
 * NOTE: Pure string inverters without a paired SMA Energy Meter return null
 * for grid OIDs. A separate meter (Shelly, SDM120, EasyHAN, etc.) is then
 * required for full energy management.
 *
 * JSON structure:
 *   { "result": { "<SERIAL>": { "<OID>": { "1": [{ "val": <VALUE> }] } } } }
 * The serial number is dynamic — parsed from the first key under "result".
 */
class SMAWebConnectHttpSource : public EnergySource {
public:
    SMAWebConnectHttpSource(const char* ip, uint16_t port = 80,
                            const char* username = "", const char* password = "")
        : ip_(ip), port_(port), username_(username), password_(password) {
        // Ports 443 and 9443 use HTTPS (newer SMA firmware with self-signed cert)
        use_https_ = (port == 443 || port == 9443);
    }

    void begin() override {
        Serial.printf("[SMA-WC] Initialized at %s:%d (auth=%s, https=%s)\n",
                      ip_.c_str(), port_, password_.length() > 0 ? "yes" : "no",
                      use_https_ ? "yes" : "no");
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 5000;
        if (millis() - last_poll_ > interval) {
            poll();
            last_poll_ = millis();
        }
    }

    float getPvPower()   const override { return pv_power_; }
    // Returns net grid power if SMA Energy Meter/SHM is paired (import>0, export<0).
    // Returns 0 if no meter is associated (pure string inverter).
    float getGridPower() const override { return grid_power_; }
    float getBatterySOC()   const override { return 0.0f; }
    float getBatteryPower() const override { return 0.0f; }
    float getMaxBatteryChargePowerW() const override { return 0.0f; }

    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power  = has_grid_meter_,  // True once SMA Energy Meter OIDs reply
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
    // Returns NAN if the key is absent or value is null/not numeric.
    // SMA returns ints for power/voltage (e.g. {"val":722}) and may also return
    // floats; accept both. Also handles array form {"val":[{"tag":...}]} as NAN.
    static float extractOidValue(JsonObject& device, const char* oid) {
        if (!device[oid].is<JsonObject>()) return NAN;
        JsonVariant v = device[oid]["1"][0]["val"];
        if (v.isNull()) return NAN;
        if (v.is<int>())   return (float)v.as<int>();
        if (v.is<float>()) return v.as<float>();
        return NAN;  // tag arrays, strings, etc.
    }

    // Logout WebConnect: POST /dyn/logout.json?sid=<sid> — liberta o slot de sessão.
    // IMPORTANTE: sempre chamar antes de limpar sid_, caso contrário o slot fica ocupado
    // até ao timeout do servidor (~10-20 min), bloqueando outros clientes.
    void logout() {
        if (sid_.length() == 0) return;
        HTTPClient http;
        WiFiClient plain_client;
        WiFiClientSecure secure_client;
        String url = String(use_https_ ? "https" : "http") + "://" + ip_ + ":" + String(port_) + "/dyn/logout.json?sid=" + sid_;
        http.setTimeout(2000);
        if (use_https_) {
            secure_client.setInsecure();
            http.begin(secure_client, url);
        } else {
            http.begin(plain_client, url);
        }
        http.addHeader("Content-Type", "application/json");
        http.POST("{}");
        http.end();
        Serial.printf("[SMA-WC] Logout OK (sid=%s liberado)\n", sid_.c_str());
        sid_ = "";
    }

    // Login WebConnect: POST /dyn/login.json {"right":"usr","pass":"..."} -> sid
    // right = "usr" (User) ou "istl" (Installer). Detectamos via username_.
    bool login() {
        if (password_.length() == 0) return true;  // Sem password — modo público

        HTTPClient http;
        WiFiClient plain_client;
        WiFiClientSecure secure_client;
        String url = String(use_https_ ? "https" : "http") + "://" + ip_ + ":" + String(port_) + "/dyn/login.json";
        http.setTimeout(4000);
        if (use_https_) {
            secure_client.setInsecure();
            http.begin(secure_client, url);
        } else {
            http.begin(plain_client, url);
        }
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
        WiFiClient plain_client;
        WiFiClientSecure secure_client;

        // Endpoint priority (different SMA firmwares expose different APIs):
        //   0 = /dyn/getAllOnlValues.json  (Sunny Boy 2.5/3.6 modern firmware — confirmed)
        //   1 = /dyn/getValues.json        (some Tripower firmware)
        //   2 = /dyn/getDashValues.json    (legacy public dashboard, may work without auth)
        // We start at 0 and bump endpoint_idx_ on err=404 until something replies.
        const char* endpoint;
        switch (endpoint_idx_) {
            case 0:  endpoint = "/dyn/getAllOnlValues.json"; break;
            case 1:  endpoint = "/dyn/getValues.json";       break;
            default: endpoint = "/dyn/getDashValues.json";   break;
        }
        String url = String(use_https_ ? "https" : "http") + "://" + ip_ + ":" + String(port_) + endpoint;
        if (sid_.length() > 0) url += "?sid=" + sid_;

        http.setTimeout(5000);  // Slightly longer for TLS handshake
        if (use_https_) {
            secure_client.setInsecure();
            http.begin(secure_client, url);
        } else {
            http.begin(plain_client, url);
        }
        http.addHeader("Content-Type", "application/json");

        // Body: getAllOnlValues / getDashValues only need destDev=[].
        // getValues additionally accepts a "keys" array, but a bare destDev=[]
        // is also valid and returns the device's full default key set.
        const char* body = "{\"destDev\":[]}";
        int code = http.POST(body);

        if (code == 401 || code == 403) {
            Serial.printf("[SMA-WC] HTTP %d — sessão expirada, refazendo login\n", code);
            http.end();
            logout();  // limpa sid_ e liberta slot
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

        // Erro aplicacional retornado pelo SMA
        if (doc["err"].is<int>()) {
            int errCode = doc["err"].as<int>();
            // err=404 → endpoint não existe neste firmware; tenta o próximo
            if (errCode == 404 && endpoint_idx_ < 2) {
                Serial.printf("[SMA-WC] %s não suportado (err=404), a tentar próximo endpoint\n", endpoint);
                endpoint_idx_++;
                return;  // Retry next cycle com novo endpoint
            }
            // err=401 → sid expirado; outros err → credenciais inválidas
            Serial.printf("[SMA-WC] App err=%d — sid expirado ou credenciais inválidas\n", errCode);
            logout();  // liberta slot antes de nova tentativa de login
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        // The serial number is the only key under "result" — iterate to find it
        JsonObject result = doc["result"].as<JsonObject>();
        bool device_seen = false;
        for (JsonPair kv : result) {
            JsonObject device = kv.value().as<JsonObject>();
            device_seen = true;

            // AC power output (PV injected) — primary value.
            // At night the inverter sleeps and returns null → treat as 0 W
            // (we are still successfully talking to the device).
            float ac_power = extractOidValue(device, "6100_40263F00");
            pv_power_ = isnan(ac_power) ? 0.0f : ac_power;
            if (isnan(ac_power)) {
                Serial.printf("[SMA-WC] PV AC = null (inversor a dormir) → 0 W\n");
            } else {
                Serial.printf("[SMA-WC] PV AC = %.0f W\n", pv_power_);
            }

            // Grid OIDs — only present if SMA Energy Meter / SHM is paired
            // feedin > 0 = exporting; draw > 0 = importing
            float feedin = extractOidValue(device, "6100_00543100");
            float draw   = extractOidValue(device, "6100_40463600");
            if (!isnan(feedin) && !isnan(draw)) {
                grid_power_    = draw - feedin;
                has_grid_meter_ = true;
                Serial.printf("[SMA-WC] Grid draw=%.0f feedin=%.0f net=%.0f W\n",
                              draw, feedin, grid_power_);
            } else if (!isnan(feedin) && isnan(draw)) {
                grid_power_    = -feedin;
                has_grid_meter_ = true;
                Serial.printf("[SMA-WC] Grid (feedin only) = %.0f W\n", feedin);
            }

            break;  // Only one device per request
        }

        if (device_seen) {
            consecutive_failures_ = 0;
            last_update_ = millis();
        } else {
            Serial.printf("[SMA-WC] No device in response\n");
            if (consecutive_failures_ < 255) consecutive_failures_++;
        }
    }

    String   ip_;
    uint16_t port_;
    String   username_;
    String   password_;
    String   sid_;
    float    pv_power_             = 0.0f;
    float    grid_power_           = 0.0f;
    bool     has_grid_meter_       = false;
    bool     use_legacy_endpoint_  = false;  // (deprecated, kept for ABI; replaced by endpoint_idx_)
    bool     use_https_            = false;   // True when port=443/9443 (newer SMA firmware)
    uint8_t  endpoint_idx_         = 0;       // 0=getAllOnlValues, 1=getValues, 2=getDashValues
    uint32_t last_poll_            = 0;
    uint32_t last_update_          = 0;
    uint8_t  consecutive_failures_ = 0;
};

#endif // SMA_WEBCONNECT_HTTP_SOURCE_H
