#ifndef ONOFRE_SSE_SOURCE_H
#define ONOFRE_SSE_SOURCE_H

#include "models/energy_source.h"
#include <WiFi.h>
#include <ArduinoJson.h>

class OnofreSSESource : public EnergySource {
public:
    OnofreSSESource(const char* ip) : ip_(ip) {}

    void begin() override {
        Serial.printf("[Source] Onofre SSE initialized at %s\n", ip_.c_str());
        connect();
    }

    void loop() override {
        // Se não estiver conectado, tenta reconectar a cada 10 segundos
        if (!client_.connected()) {
            if (millis() - last_reconnect_ > 10000) {
                connect();
                last_reconnect_ = millis();
            }
            return;
        }

        // Lê o stream SSE
        while (client_.available()) {
            String line = client_.readStringUntil('\n');
            line.trim();

            if (line.startsWith("data:")) {
                String jsonData = line.substring(5);
                jsonData.trim();
                parseData(jsonData);
                last_update_ok_ = millis();
            }
        }

        // Timeout: Se não recebermos dados há 30 segundos, reconecta
        if (millis() - last_update_ok_ > 30000) {
            Serial.println("[Source] Onofre SSE Timeout - Reconnecting...");
            client_.stop();
            online_ = false;
        }
    }

    float getPvPower() const override { return 0; }
    float getGridPower() const override { return grid_power_; }
    float getBatterySOC() const override { return 0; }
    float getBatteryPower() const override { return 0; }
    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power = false,
            .has_soc = false,
            .has_ess_power = false,
            .has_max_charge_power = false
        };
    }
    const char* getName() const override { return "Onofre SSE"; }
    bool hasError() const override { return !online_ && (millis() - last_update_ok_ > 30000); }
    bool isOnline() override { return client_.connected() || (millis() - last_update_ok_ < 30000); }
    uint32_t getLastUpdateMs() const override { return last_update_ok_; }  // Return actual SSE event timestamp

private:
    void connect() {
        client_.setTimeout(1500);
        if (client_.connect(ip_.c_str(), 80, 1500)) {
            client_.print("GET /events HTTP/1.1\r\n");
            client_.print("Host: " + ip_ + "\r\n");
            client_.print("Accept: text/event-stream\r\n");
            client_.print("Connection: keep-alive\r\n\r\n");
            
            // Wait for and validate HTTP response
            unsigned long start = millis();
            while (!client_.available()) {
                if (millis() - start > 1500) {
                    Serial.println("[Source] Onofre SSE response timeout");
                    client_.stop();
                    return;
                }
                delay(10);
            }
            String status_line = client_.readStringUntil('\n');
            if (status_line.indexOf("200") < 0) {
                Serial.printf("[Source] Onofre SSE bad response: %s\n", status_line.c_str());
                client_.stop();
                return;
            }
            // Skip remaining headers
            while (client_.available()) {
                String header = client_.readStringUntil('\n');
                header.trim();
                if (header.length() == 0) break; // Empty line = end of headers
            }
            
            Serial.println("[Source] Onofre SSE connected");
            last_update_ok_ = millis();
            online_ = true;
        } else {
            Serial.println("[Source] Onofre SSE connection failed");
            online_ = false;
        }
    }

    void parseData(const String& json) {
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, json);
        if (!error) {
            float power = doc["power"] | 0.0f;
            float export_p = doc["export"] | 0.0f;
            // No HAN, 'power' é importação e 'export' é exportação
            // O SolarDiverter espera Balanço da Rede: + Import, - Export
            grid_power_ = power - export_p;
        }
    }

    String ip_;
    WiFiClient client_;
    float grid_power_ = 0;
    bool online_ = false;
    uint32_t last_reconnect_ = 0;
    uint32_t last_update_ok_ = 0;
};

#endif
