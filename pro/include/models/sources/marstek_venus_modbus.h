#ifndef MARSTEK_VENUS_MODBUS_H
#define MARSTEK_VENUS_MODBUS_H

#include "models/energy_source.h"
#include <WiFi.h>
#include "logger.h"

/**
 * @brief AC-coupled battery — Modbus TCP client (Marstek Venus E/A/D, Anker SOLIX)
 *
 * Reads SOC + battery power from a standalone AC battery (no hybrid inverter).
 * Register addresses, SOC scale, power width (16/32-bit), function code (FC03/FC04),
 * word order and sign are configurable — presets live in source_factory.h.
 *
 * Default register maps (aligned with https://github.com/ViperRNMC/marstek_venus_modbus):
 *   Venus E v3 (Ethernet):      SOC 34002 (÷10) | Power 30001 (int16) | FC03
 *   Venus E v1/v2 (Elfin-EW11): SOC 32104 (×1)  | Power 32102 (int32) | FC03
 *   Venus A / D:                SOC 34002 (÷10) | Power 30001 (int16) | FC03
 *   Anker SOLIX Max AC/E5000:   SOC 10014 (×1)  | Power 10008 (int32) | FC04, inverted sign
 *
 * Sign convention (SolarDiverter):
 *   battery_power > 0 → charging (absorbing PV surplus)
 *   battery_power < 0 → discharging (supplying load)
 *
 * Sources:
 *   - https://github.com/ViperRNMC/marstek_venus_modbus
 *   - https://github.com/ffunes/Omnibattery (Anker SOLIX registers — reference only, GPL)
 */
class MarstekVenusModbusTCP : public EnergySource {
public:
    /**
     * @param ip            IP address of battery or RS485→TCP bridge
     * @param port          TCP port (default 502)
     * @param slave_id      Modbus slave/unit ID (default 1)
     * @param soc_reg       Register for SOC readout
     * @param power_reg     Register for battery power (1 or 2 registers)
     * @param soc_div10     If true, divide raw SOC by 10 (deci-percent)
     * @param use_input_regs Use FC04 (input registers) instead of FC03
     * @param power_32bit   Read power as int32 (2 registers) instead of int16
     * @param swap_words    Swap high/low word for 32-bit power
     * @param invert_sign   Invert battery power sign
     * @param name          Display name for logs
     */
    MarstekVenusModbusTCP(const char* ip, uint16_t port = 502, uint8_t slave_id = 1,
                          uint16_t soc_reg = 32104, uint16_t power_reg = 32102,
                          bool soc_div10 = true,
                          bool use_input_regs = false,
                          bool power_32bit = false,
                          bool swap_words = false,
                          bool invert_sign = false,
                          const char* name = "Marstek Venus (Modbus TCP)")
        : ip_(ip), port_(port), slave_id_(slave_id),
          soc_reg_(soc_reg), power_reg_(power_reg), soc_div10_(soc_div10),
          use_input_regs_(use_input_regs), power_32bit_(power_32bit),
          swap_words_(swap_words), invert_sign_(invert_sign), name_(name) {}

    void begin() override {
        LOGI("BAT_AC", "Init: %s @ %s:%d (Slave %d, SOC_reg=%d %s, Pwr_reg=%d %s/%s%s)",
             name_.c_str(), ip_.c_str(), port_, slave_id_, soc_reg_,
             soc_div10_ ? "/10" : "x1",
             power_reg_, power_32bit_ ? "32bit" : "16bit",
             use_input_regs_ ? "FC04" : "FC03",
             invert_sign_ ? " inv" : "");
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

    const char* getName()  const override { return name_.c_str(); }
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
    bool     use_input_regs_;
    bool     power_32bit_;
    bool     swap_words_;
    bool     invert_sign_;
    String   name_;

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
            LOGW("BAT_AC", "Connection failed to %s:%d (%d failures)",
                 ip_.c_str(), port_, consecutive_failures_ + 1);
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        // ---- read SOC register ----
        uint16_t soc_raw = 0;
        if (!readReg(client, soc_reg_, 1, &soc_raw)) {
            client.stop();
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }
        float soc = soc_div10_ ? (soc_raw / 10.0f) : (float)soc_raw;
        if (soc > 100.0f) soc = 100.0f;
        if (soc < 0.0f)   soc = 0.0f;

        // ---- read Battery Power register (int16 or int32, signed, W) ----
        int32_t power_raw = 0;
        uint16_t words[2] = {0, 0};
        if (power_32bit_) {
            if (!readReg(client, power_reg_, 2, words)) {
                client.stop();
                has_error_ = true;
                if (consecutive_failures_ < 255) consecutive_failures_++;
                return;
            }
            uint32_t raw = swap_words_ ? ((uint32_t)words[1] << 16) | words[0]
                                       : ((uint32_t)words[0] << 16) | words[1];
            power_raw = (int32_t)raw;
        } else {
            if (!readReg(client, power_reg_, 1, words)) {
                client.stop();
                has_error_ = true;
                if (consecutive_failures_ < 255) consecutive_failures_++;
                return;
            }
            power_raw = (int16_t)words[0];
        }

        client.stop();

        battery_soc_   = soc;
        battery_power_ = invert_sign_ ? -(float)power_raw : (float)power_raw;
        has_error_     = false;
        consecutive_failures_ = 0;
        last_update_ms_ = millis();

        LOGI("BAT_AC", "SOC=%.1f%% Power=%.0fW", battery_soc_, battery_power_);
    }

    // -----------------------------------------------------------------------
    // Modbus TCP: read N registers (FC03 holding or FC04 input)
    bool readReg(WiFiClient& client, uint16_t reg, uint8_t count, uint16_t* out) {
        transaction_id_++;
        uint8_t fc = use_input_regs_ ? 0x04 : 0x03;
        uint8_t frame[12] = {
            (uint8_t)(transaction_id_ >> 8), (uint8_t)(transaction_id_ & 0xFF),
            0x00, 0x00,            // Protocol ID
            0x00, 0x06,            // Length
            slave_id_,             // Unit ID
            fc,                    // FC: Read Holding (03) or Input (04)
            (uint8_t)(reg >> 8), (uint8_t)(reg & 0xFF),
            0x00, count            // Register count
        };
        client.write(frame, sizeof(frame));

        size_t expected = 9 + 2 * (size_t)count;  // 9 header + N*2 data bytes
        unsigned long start = millis();
        while (client.available() < (int)expected) {
            if (millis() - start > 1500) {
                LOGW("BAT_AC", "Timeout reading reg %d", reg);
                return false;
            }
            delay(5);
        }
        int len = client.read(buffer_, sizeof(buffer_));
        if (len < (int)(9 + 2 * count)) return false;
        if (buffer_[7] != fc) {
            LOGW("BAT_AC", "Modbus error 0x%02X on reg %d", buffer_[7], reg);
            return false;
        }
        for (uint8_t i = 0; i < count; i++) {
            out[i] = (uint16_t)((buffer_[9 + 2 * i] << 8) | buffer_[10 + 2 * i]);
        }
        return true;
    }
};

#endif // MARSTEK_VENUS_MODBUS_H
