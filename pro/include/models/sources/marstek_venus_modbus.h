#ifndef MARSTEK_VENUS_MODBUS_H
#define MARSTEK_VENUS_MODBUS_H

#include "models/energy_source.h"
#include <WiFi.h>
#include "logger.h"

/**
 * @brief Marstek Venus E AC-coupled battery — Modbus TCP client
 *
 * Compatible with:
 *   - Venus E v3 (native Ethernet, no bridge required)
 *   - Venus E v1/v2 via Elfin-EW11 RS485→WiFi/TCP bridge
 *
 * Default connection:
 *   - Port: 502 (Modbus TCP standard)
 *   - Slave ID: 1
 *   - Modbus function: 0x03 (Read Holding Registers)
 *
 * Key registers (configurable via UI for other battery types):
 *
 *  Venus E v3 (Ethernet native):
 *   - SOC:          32104  (uint16, ÷10 → %)
 *   - Battery Power: 32102 (int16, W; positive = charging, negative = discharging)
 *
 *  Venus E v1/v2 (via Elfin-EW11 bridge):
 *   - SOC:          34002  (uint16, ÷10 → %)
 *   - Battery Power: 30001 (int16, W; positive = charging, negative = discharging)
 *
 * Sign convention (SolarDiverter):
 *   battery_power > 0 → charging (absorbing PV surplus)
 *   battery_power < 0 → discharging (supplying load)
 *
 * Sources:
 *   - https://github.com/ViperRNMC/marstek_venus_modbus
 *   - Marstek Venus E Modbus documentation
 */
class MarstekVenusModbusTCP : public EnergySource {
public:
    /**
     * @param ip        IP address of battery (v3) or bridge (v1/v2)
     * @param port      TCP port (default 502)
     * @param slave_id  Modbus slave/unit ID (default 1)
     * @param soc_reg   Register for SOC readout (default 32104 for v3)
     * @param power_reg Register for battery power (default 32102 for v3)
     * @param soc_div10 If true, divide raw SOC value by 10 (v3 default)
     */
    MarstekVenusModbusTCP(const char* ip, uint16_t port = 502, uint8_t slave_id = 1,
                          uint16_t soc_reg = 32104, uint16_t power_reg = 32102,
                          bool soc_div10 = true)
        : ip_(ip), port_(port), slave_id_(slave_id),
          soc_reg_(soc_reg), power_reg_(power_reg), soc_div10_(soc_div10) {}

    void begin() override {
        LOGI("MARSTEK", "Init: %s:%d (Slave %d, SOC_reg=%d, Power_reg=%d)",
             ip_.c_str(), port_, slave_id_, soc_reg_, power_reg_);
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 5000;
        if (millis() - last_poll_ < interval) return;
        last_poll_ = millis();
        poll();
    }

    float getPvPower()   const override { return 0.0f; }
    float getGridPower() const override { return 0.0f; }
    float getBatterySOC()   const override { return battery_soc_; }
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

    const char* getName()  const override { return "Marstek Venus (Modbus TCP)"; }
    bool hasError()        const override { return has_error_; }
    bool isOnline()              override { return !has_error_; }
    uint8_t getConsecutiveFailures() const override { return consecutive_failures_; }
    uint32_t getLastUpdateMs()       const override { return last_update_ms_; }

private:
    String   ip_;
    uint16_t port_;
    uint8_t  slave_id_;
    uint16_t soc_reg_;
    uint16_t power_reg_;
    bool     soc_div10_;

    float    battery_soc_   = 0.0f;
    float    battery_power_ = 0.0f;
    bool     has_error_     = true;

    uint32_t last_poll_      = 0;
    uint32_t last_update_ms_ = 0;
    uint16_t transaction_id_ = 0;
    uint8_t  buffer_[64]     = {};
    uint8_t  consecutive_failures_ = 0;

    // -----------------------------------------------------------------------
    void poll() {
        WiFiClient client;
        client.setTimeout(1000);

        if (!client.connect(ip_.c_str(), port_, 1500)) {
            LOGW("MARSTEK", "Connection failed to %s:%d (%d failures)",
                 ip_.c_str(), port_, consecutive_failures_ + 1);
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        // ---- read SOC register (uint16, always holding, single reg) ----
        uint16_t soc_raw = 0;
        if (!readHoldingU16(client, soc_reg_, soc_raw)) {
            client.stop();
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }
        float soc = soc_div10_ ? (soc_raw / 10.0f) : (float)soc_raw;
        if (soc > 100.0f) soc = 100.0f;
        if (soc < 0.0f)   soc = 0.0f;

        // ---- read Battery Power register (int16, signed, W) ----
        int16_t power_raw = 0;
        if (!readHoldingS16(client, power_reg_, power_raw)) {
            client.stop();
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        client.stop();

        battery_soc_   = soc;
        battery_power_ = (float)power_raw;  // Marstek: +charge, -discharge (same as our convention)
        has_error_     = false;
        consecutive_failures_ = 0;
        last_update_ms_ = millis();

        LOGI("MARSTEK", "SOC=%.1f%% Power=%.0fW", battery_soc_, battery_power_);
    }

    // -----------------------------------------------------------------------
    // Modbus TCP: read one holding register (uint16)
    bool readHoldingU16(WiFiClient& client, uint16_t reg, uint16_t& out) {
        transaction_id_++;
        uint8_t frame[12] = {
            (uint8_t)(transaction_id_ >> 8), (uint8_t)(transaction_id_ & 0xFF),
            0x00, 0x00,            // Protocol ID
            0x00, 0x06,            // Length
            slave_id_,             // Unit ID
            0x03,                  // FC: Read Holding Registers
            (uint8_t)(reg >> 8), (uint8_t)(reg & 0xFF),
            0x00, 0x01             // Count = 1 register
        };
        client.write(frame, sizeof(frame));

        size_t expected = 9 + 2;  // 9 header + 2 data bytes
        unsigned long start = millis();
        while (client.available() < (int)expected) {
            if (millis() - start > 1500) {
                LOGW("MARSTEK", "Timeout reading reg %d", reg);
                return false;
            }
            delay(5);
        }
        int len = client.read(buffer_, sizeof(buffer_));
        if (len < 11) return false;
        if (buffer_[7] != 0x03) {
            LOGW("MARSTEK", "Modbus error 0x%02X on reg %d", buffer_[7], reg);
            return false;
        }
        out = (uint16_t)((buffer_[9] << 8) | buffer_[10]);
        return true;
    }

    // Modbus TCP: read one holding register (int16 signed)
    bool readHoldingS16(WiFiClient& client, uint16_t reg, int16_t& out) {
        uint16_t raw = 0;
        if (!readHoldingU16(client, reg, raw)) return false;
        out = (int16_t)raw;
        return true;
    }
};

#endif // MARSTEK_VENUS_MODBUS_H
