#pragma once
/**
 * @file mqtt_energy_source.h
 * @brief MQTT-based energy source - subscribes to topics for power values
 * 
 * Compatible with any MQTT publisher (Home Assistant, Node-RED, etc.)
 * Subscribes to configurable topics for grid_power, solar_power, battery_power, battery_soc
 * 
 * SIGN CONVENTION (user must configure source to match):
 * - grid_power:    Positive = importing from grid, Negative = exporting to grid
 * - battery_power: Positive = charging (into battery), Negative = discharging (from battery)
 * - solar_power:   Always positive
 * - battery_soc:   0-100%
 */

#include "models/energy_source.h"
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

class MqttEnergySource : public EnergySource {
public:
    MqttEnergySource(const String& broker, uint16_t port, 
                     const String& topicGrid, const String& topicSolar = "",
                     const String& topicBattery = "", const String& topicSoc = "",
                     const String& user = "", const String& pass = "")
        : broker_(broker), port_(port), 
          topicGrid_(topicGrid), topicSolar_(topicSolar),
          topicBattery_(topicBattery), topicSoc_(topicSoc),
          user_(user), pass_(pass),
          mqttClient_(wifiClient_) {
    }

    void begin() override {
        mqttClient_.setServer(broker_.c_str(), port_);
        // Timeouts curtos: evitar que connect/read de ligação morta bloqueiem o
        // loop principal 15-30s (default PubSubClient) — a fonte é polida no loop.
        mqttClient_.setSocketTimeout(3);
        mqttClient_.setKeepAlive(15);
        wifiClient_.setTimeout(3);
        mqttClient_.setCallback([this](char* topic, byte* payload, unsigned int length) {
            this->handleMessage(topic, payload, length);
        });
        reconnect();
    }

    void loop() override {
        if (!mqttClient_.connected()) {
            if (millis() - lastReconnectAttempt_ > 5000) {
                lastReconnectAttempt_ = millis();
                reconnect();
            }
        }
        
        if (mqttClient_.connected()) {
            mqttClient_.loop();
            online_ = (millis() - lastMessageTime_ < 30000); // 30s timeout
        } else {
            online_ = false;
        }
    }

    float getPvPower() const override { return solarPower_; }
    float getGridPower() const override { return gridPower_; }
    float getBatterySOC() const override { return batterySoc_; }
    float getBatteryPower() const override { return batteryPower_; }
        float getMaxBatteryChargePowerW() const override { return 0.0f; }
        EnergySourceCapabilities capabilities() const override {
            return {
                .has_export_power = true,
                .has_pv_power = !topicSolar_.isEmpty(),
                .has_soc = !topicSoc_.isEmpty(),
                .has_ess_power = !topicBattery_.isEmpty(),
                .has_max_charge_power = false
            };
        }
        const char* getName() const override { return "MQTT Source"; }
    bool hasError() const override { return !online_; }
    bool isOnline() override { return online_; }

private:
    String broker_;
    uint16_t port_;
    String topicGrid_;
    String topicSolar_;
    String topicBattery_;
    String topicSoc_;
    String user_;
    String pass_;
    
    WiFiClient wifiClient_;
    PubSubClient mqttClient_;
    
    unsigned long lastReconnectAttempt_ = 0;
    unsigned long lastMessageTime_ = 0;
    bool online_ = false;
    
    float gridPower_ = 0;
    float solarPower_ = 0;
    float batteryPower_ = 0;
    float batterySoc_ = 0;

    void reconnect() {
        String clientId = "SolarDiverter-src-" + String((uint32_t)ESP.getEfuseMac(), HEX);
        
        bool connected;
        if (user_.length() > 0) {
            connected = mqttClient_.connect(clientId.c_str(), user_.c_str(), pass_.c_str());
        } else {
            connected = mqttClient_.connect(clientId.c_str());
        }
        
        if (connected) {
            // Subscribe to topics
            if (topicGrid_.length() > 0) {
                mqttClient_.subscribe(topicGrid_.c_str());
            }
            if (topicSolar_.length() > 0) {
                mqttClient_.subscribe(topicSolar_.c_str());
            }
            if (topicBattery_.length() > 0) {
                mqttClient_.subscribe(topicBattery_.c_str());
            }
            if (topicSoc_.length() > 0) {
                mqttClient_.subscribe(topicSoc_.c_str());
            }
        }
    }

    void handleMessage(char* topic, byte* payload, unsigned int length) {
        lastMessageTime_ = millis();
        
        // Parse value from payload
        String payloadStr;
        for (unsigned int i = 0; i < length; i++) {
            payloadStr += (char)payload[i];
        }
        float value = payloadStr.toFloat();
        
        String topicStr = String(topic);
        
        if (topicStr == topicGrid_) {
            gridPower_ = value;
        } else if (topicStr == topicSolar_) {
            solarPower_ = value;
        } else if (topicStr == topicBattery_) {
            batteryPower_ = value;
        } else if (topicStr == topicSoc_) {
            batterySoc_ = value;
        }
    }
};
