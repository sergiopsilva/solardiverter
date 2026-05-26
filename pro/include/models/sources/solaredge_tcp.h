#ifndef SOLAREDGE_TCP_H
#define SOLAREDGE_TCP_H

#include "models/energy_source.h"
#include <WiFi.h>
#include <math.h>

/**
 * SolarEdge Modbus TCP driver with SunSpec scale factor support.
 *
 * Tested register map (matches FreeDS pablozg/freeds):
 *   PV AC Power : reg 40084 (S16) + scale factor at reg 40085 (S16)
 *   Grid Power  : reg 40206 (S16, meter) + scale factor at reg 40207 (S16)
 *
 * Scale: actual_W = raw_s16 * pow(10, sf_s16)
 * Example SF = -1 -> actual = raw * 0.1
 * Example SF =  0 -> actual = raw * 1   (most common)
 *
 * Port: 502 (standard, old SolarEdge used 1502).
 * Requires SolarEdge SmartMeter for grid power reading.
 * Grid sign: positive = import, negative = export.
 */
class SolarEdgeModbusTCP : public EnergySource {
public:
    SolarEdgeModbusTCP(const char* ip, uint16_t port = 502, uint8_t slave_id = 1)
        : ip_(ip), port_(port), slave_id_(slave_id) {}

    void begin() override {
        Serial.printf("[SolarEdge] Init: %s:%d (Slave %d)\n", ip_.c_str(), port_, slave_id_);
    }

    void loop() override {
        uint32_t poll_interval = (consecutive_failures_ >= 3) ? 15000 : 5000;
        if (millis() - last_poll_ < poll_interval) return;
        last_poll_ = millis();
        poll();
    }

    float getPvPower()  const override { return pv_power_; }
    float getGridPower() const override { return grid_power_; }
    float getBatterySOC()  const override { return 0.0f; }
    float getBatteryPower() const override { return 0.0f; }
    float getMaxBatteryChargePowerW() const override { return 0.0f; }

    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power     = true,
            .has_soc          = false,
            .has_ess_power    = false,
            .has_max_charge_power = false
        };
    }
    const char* getName() const override { return "SolarEdge (SunSpec)"; }
    bool hasError() const override { return has_error_; }
    bool isOnline() override { return !has_error_; }

private:
    String   ip_;
    uint16_t port_;
    uint8_t  slave_id_;

    float pv_power_   = 0;
    float grid_power_ = 0;
    bool  has_error_  = true;

    uint32_t last_poll_ = 0;
    uint16_t transaction_id_ = 0;
    uint8_t  buffer_[32];
    uint8_t  consecutive_failures_ = 0;

    // Apply SunSpec scale factor: value * 10^sf
    // Returns NaN-sentinel (999999) if either raw or sf is the S16 NaN sentinel 0x8000
    static float applyScaleFactor(int16_t raw, int16_t sf) {
        if (raw == (int16_t)0x8000) return 0.0f;  // SunSpec S16 NaN
        if (sf  == (int16_t)0x8000) return (float)raw;  // unknown SF -> assume x1
        return (float)raw * powf(10.0f, (float)sf);
    }

    void poll() {
        WiFiClient client;
        client.setTimeout(2000);
        if (!client.connect(ip_.c_str(), port_, 1000)) {
            Serial.println("[SolarEdge] Connection failed");
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        bool success = false;

        // --- PV AC Power: reg 40084 (S16) + SF at 40085 (S16) ---
        if (readHoldingRegs(client, 40084, 2)) {
            int16_t raw = (int16_t)((buffer_[9]  << 8) | buffer_[10]);
            int16_t sf  = (int16_t)((buffer_[11] << 8) | buffer_[12]);
            float pv = applyScaleFactor(raw, sf);
            pv_power_ = (pv > 0) ? pv : 0.0f;  // AC power output can't be negative
            success = true;
            Serial.printf("[SolarEdge] PV raw=%d SF=%d -> %.1fW\n", raw, sf, pv_power_);
        }

        // --- Grid Power (meter): reg 40206 (S16) + SF at 40207 (S16) ---
        if (readHoldingRegs(client, 40206, 2)) {
            int16_t raw = (int16_t)((buffer_[9]  << 8) | buffer_[10]);
            int16_t sf  = (int16_t)((buffer_[11] << 8) | buffer_[12]);
            grid_power_ = applyScaleFactor(raw, sf);
            // SolarEdge SmartMeter: positive = importing, negative = exporting
            // This matches our convention, no inversion needed
            Serial.printf("[SolarEdge] Grid raw=%d SF=%d -> %.1fW\n", raw, sf, grid_power_);
        }

        client.stop();

        if (success) {
            has_error_ = false;
            consecutive_failures_ = 0;
        } else {
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
        }
    }

    bool readHoldingRegs(WiFiClient& client, uint16_t start_addr, uint16_t count) {
        transaction_id_++;
        uint8_t frame[] = {
            (uint8_t)(transaction_id_ >> 8), (uint8_t)(transaction_id_ & 0xFF),
            0x00, 0x00, 0x00, 0x06,
            slave_id_,
            0x03,  // FC03: Read Holding Registers
            (uint8_t)(start_addr >> 8), (uint8_t)(start_addr & 0xFF),
            (uint8_t)(count >> 8), (uint8_t)(count & 0xFF)
        };
        client.write(frame, sizeof(frame));

        size_t expected = 9 + count * 2;
        unsigned long start = millis();
        while (client.available() < (int)expected) {
            if (millis() - start > 2000) {
                Serial.printf("[SolarEdge] Timeout reg %d\n", start_addr);
                return false;
            }
            delay(10);
        }

        int len = client.read(buffer_, sizeof(buffer_));
        if (len < 9) return false;
        if (buffer_[7] & 0x80) {
            Serial.printf("[SolarEdge] Exception FC=0x%02X reg=%d\n", buffer_[7], start_addr);
            return false;
        }
        return true;
    }
};

#endif
