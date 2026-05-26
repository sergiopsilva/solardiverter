#ifndef MODBUS_TCP_GENERIC_H
#define MODBUS_TCP_GENERIC_H

#include "models/energy_source.h"
#include <WiFi.h>
#include "logger.h"

// Generic Modbus TCP Source for ESP32
// Supports Grid Power, PV Power and Battery Power (optional)
// Battery convention: Positive = charging, Negative = discharging
// Use battery_invert=true for inverters with opposite convention
// Supports both Holding Registers (FC 0x03) and Input Registers (FC 0x04)

class ModbusTcpGenericSource : public EnergySource {
public:
    // Enhanced constructor with all options
    ModbusTcpGenericSource(const char* ip, uint16_t port, uint8_t slave_id,
                       uint16_t grid_reg, uint16_t pv_reg, float scale,
                       uint16_t soc_reg = 0, uint16_t battery_reg = 0, 
                       bool battery_invert = false, bool use_input_registers = false,
                       bool use_32bit = true, bool swap_words = false, bool soc_scale_10 = true,
                       uint8_t phase_count = 1,
                       uint16_t grid_reg_l2 = 0, uint16_t grid_reg_l3 = 0,
                       uint16_t load_reg = 0, uint16_t load_reg_l2 = 0, uint16_t load_reg_l3 = 0)
        : ip_(ip), port_(port), slave_(slave_id),
          grid_reg_(grid_reg), pv_reg_(pv_reg), soc_reg_(soc_reg), battery_reg_(battery_reg),
          scale_(scale), battery_invert_(battery_invert), use_input_registers_(use_input_registers),
          use_32bit_(use_32bit), swap_words_(swap_words), soc_scale_10_(soc_scale_10),
          phase_count_(phase_count),
          grid_reg_l2_(grid_reg_l2), grid_reg_l3_(grid_reg_l3),
          load_reg_(load_reg), load_reg_l2_(load_reg_l2), load_reg_l3_(load_reg_l3) {
        snprintf(name_buffer_, sizeof(name_buffer_), "Generic %s", ip);
    }

    void begin() override {
        const char* fc_name = use_input_registers_ ? "Input(0x04)" : "Holding(0x03)";
        const char* bits = use_32bit_ ? "32bit" : "16bit";
        LOGI("MODBUS", "Init Generic Modbus TCP: %s:%d Slave=%d GridReg=%d PVReg=%d SOCReg=%d BattReg=%d Scale=%.3f FC=%s Bits=%s Swap=%d",
             ip_.c_str(), port_, slave_, grid_reg_, pv_reg_, soc_reg_, battery_reg_, scale_, fc_name, bits, swap_words_);
    }

    void loop() override {
        uint32_t poll_interval = (consecutive_failures_ >= 3) ? 15000 : 3000;
        if (millis() - last_poll_ < poll_interval) return;
        last_poll_ = millis();

        // Force reconnect before each poll if previous attempt failed
        // This is critical for devices that close the TCP connection after each
        // transaction (e.g. SMA Sunny Boy/Tripower, some Huawei models).
        // client_.connected() can return true even on a dead (half-open) TCP
        // connection, causing silent timeouts on the next write.
        if (consecutive_failures_ > 0 && client_.connected()) {
            LOGI("MODBUS", "Closing stale connection before retry (%d failures).", consecutive_failures_);
            client_.stop();
            delay(50);
        }

        // Try to connect if not connected
        if (!client_.connected()) {
            client_.setTimeout(2000);
            if (!client_.connect(ip_.c_str(), port_)) {
                static uint32_t last_warn = 0;
                if (millis() - last_warn > 10000) {
                    last_warn = millis();
                    LOGW("MODBUS", "Connection failed to %s:%d", ip_.c_str(), port_);
                }
                has_error_ = true;
                if (consecutive_failures_ < 255) consecutive_failures_++;
                return;
            }
            LOGI("MODBUS", "Connected to %s:%d", ip_.c_str(), port_);
            has_error_ = false;
        }

        bool read_ok = false;

        // GRID POWER
        float g = use_32bit_ ? readRegisterSigned32(grid_reg_) : readRegisterSigned16(grid_reg_);
        if (g != INVALID_VALUE) {
            grid_power_ = g * scale_;
            read_ok = true;
            LOGI("MODBUS", "Grid raw=%d scaled=%.1fW", (int)g, grid_power_);

            // GRID L2+L3 (3-phase only)
            if (phase_count_ >= 3) {
                if (grid_reg_l2_ > 0) {
                    float g2 = use_32bit_ ? readRegisterSigned32(grid_reg_l2_) : readRegisterSigned16(grid_reg_l2_);
                    if (g2 != INVALID_VALUE) grid_power_ += g2 * scale_;
                }
                if (grid_reg_l3_ > 0) {
                    float g3 = use_32bit_ ? readRegisterSigned32(grid_reg_l3_) : readRegisterSigned16(grid_reg_l3_);
                    if (g3 != INVALID_VALUE) grid_power_ += g3 * scale_;
                }
            }
        }

        // PV POWER (optional)
        if (pv_reg_ > 0) {
            float pv = use_32bit_ ? readRegisterSigned32(pv_reg_) : readRegisterSigned16(pv_reg_);
            if (pv != INVALID_VALUE) {
                pv_power_ = pv * scale_;
                read_ok = true;  // PV alone is sufficient (e.g. SMA Sunny Boy string — no grid meter)
                LOGI("MODBUS", "PV raw=%d scaled=%.1fW", (int)pv, pv_power_);
            }
        }

        // BATTERY SOC (optional) - always read as 16-bit unsigned
        if (soc_reg_ > 0) {
            float soc = readRegister16(soc_reg_);
            if (soc != INVALID_VALUE) {
                battery_soc_ = soc_scale_10_ ? (soc / 10.0f) : soc; // Sigenergy uses 0-1000, others use 0-100
                if (battery_soc_ > 100.0f) battery_soc_ = 100.0f;
                if (battery_soc_ < 0.0f) battery_soc_ = 0.0f;
                LOGI("MODBUS", "SOC raw=%.0f scaled=%.1f%% (scale10=%d)", soc, battery_soc_, soc_scale_10_);
            }
        }

        // BATTERY POWER (optional)
        if (battery_reg_ > 0) {
            float batt = use_32bit_ ? readRegisterSigned32(battery_reg_) : readRegisterSigned16(battery_reg_);
            if (batt != INVALID_VALUE) {
                battery_power_ = batt * scale_;
                if (battery_invert_) battery_power_ = -battery_power_;
                LOGI("MODBUS", "Batt raw=%d scaled=%.1fW inv=%d", (int)batt, battery_power_, battery_invert_);
            }
        }

        // HOUSE/LOAD POWER (optional, e.g. Victron reg 817 = AC Consumption L1)
        if (load_reg_ > 0) {
            float h = readRegister16(load_reg_);  // uint16, always positive
            if (h != INVALID_VALUE) {
                house_power_ = h * scale_;
                if (phase_count_ >= 3) {
                    if (load_reg_l2_ > 0) {
                        float h2 = readRegister16(load_reg_l2_);
                        if (h2 != INVALID_VALUE) house_power_ += h2 * scale_;
                    }
                    if (load_reg_l3_ > 0) {
                        float h3 = readRegister16(load_reg_l3_);
                        if (h3 != INVALID_VALUE) house_power_ += h3 * scale_;
                    }
                }
                LOGI("MODBUS", "House power=%.1fW (%d phases)", house_power_, phase_count_);
            }
        }

        if (read_ok) {
            last_update_ = millis();
            has_error_ = false;
            consecutive_failures_ = 0;
        } else {
            if (consecutive_failures_ < 255) consecutive_failures_++;
            // Disconnect immediately on any read failure so the next poll
            // triggers a clean reconnect (essential for SMA and other devices
            // that close the TCP connection after each transaction).
            if (client_.connected()) {
                client_.stop();
            }
        }
    }

    // Interface implementations
    float getPvPower() const override { return pv_power_; }
    float getGridPower() const override { return grid_power_; }
    float getBatterySOC() const override { return battery_soc_; }
    float getBatteryPower() const override { return battery_power_; }
    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    float getHousePower() const override { return house_power_; }

    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power = true,
            .has_soc = true,
            .has_ess_power = true,
            .has_max_charge_power = false
        };
    }

    const char* getName() const override { return name_buffer_; }
    bool hasError() const override { return has_error_; }
    bool isOnline() override { return client_.connected() && !has_error_; }
    uint32_t getLastUpdateMs() const override { return last_update_; }

private:
    static constexpr float INVALID_VALUE = -999999.0f;

    String ip_;
    uint16_t port_;
    uint8_t slave_;
    uint16_t grid_reg_;
    uint16_t pv_reg_;
    uint16_t soc_reg_;
    uint16_t battery_reg_;
    float scale_;
    bool battery_invert_;
    bool use_input_registers_;  // If true, use FC 0x04 instead of FC 0x03
    bool use_32bit_;            // If true, read 32-bit (2 registers) for power values
    bool swap_words_;           // If true, swap high/low words for 32-bit
    bool soc_scale_10_;         // If true, SOC value is 0-1000 (divide by 10), else 0-100
    uint8_t phase_count_;       // 1=monofasico, 3=trifasico
    uint16_t grid_reg_l2_;      // L2 grid power register (0 if unused)
    uint16_t grid_reg_l3_;      // L3 grid power register (0 if unused)
    uint16_t load_reg_;          // House/load power register (e.g. Victron reg 817)
    uint16_t load_reg_l2_;      // L2 house power register (0 if unused)
    uint16_t load_reg_l3_;      // L3 house power register (0 if unused)
    uint32_t last_poll_ = 0;
    uint32_t last_update_ = 0;
    bool has_error_ = true;
    uint8_t consecutive_failures_ = 0;

    float grid_power_ = 0;
    float pv_power_ = 0;
    float battery_soc_ = 0;
    float battery_power_ = 0;
    float house_power_ = 0;

    char name_buffer_[64];

    WiFiClient client_;
    uint16_t transaction_id_ = 0;

    // Basic Modbus TCP read (16-bit unsigned) - for SOC
    float readRegister16(uint16_t reg_addr) {
        if (!client_.connected()) return INVALID_VALUE;

        while (client_.available()) client_.read();

        uint8_t adu[12];
        transaction_id_++;

        adu[0] = (transaction_id_ >> 8) & 0xFF;
        adu[1] = transaction_id_ & 0xFF;
        adu[2] = 0; adu[3] = 0;
        adu[4] = 0; adu[5] = 6;
        adu[6] = slave_;
        adu[7] = use_input_registers_ ? 0x04 : 0x03;  // Input or Holding Registers
        adu[8] = (reg_addr >> 8) & 0xFF;
        adu[9] = reg_addr & 0xFF;
        adu[10] = 0;
        adu[11] = 1; // Read 1 register (16 bits)

        client_.write(adu, 12);

        uint32_t start = millis();
        while (client_.available() < 9) {
            if (millis() - start > 2000) {
                LOGW("MODBUS", "Timeout reading reg %d (16u) — closing connection", reg_addr);
                client_.stop();
                return INVALID_VALUE;
            }
            delay(10);
        }

        uint8_t head[9];
        client_.read(head, 9);

        if (head[7] & 0x80) {
            uint8_t err_code = 0;
            if (client_.available()) err_code = client_.read();
            LOGW("MODBUS", "Error FC=0x%02X reg=%d err=0x%02X", head[7], reg_addr, err_code);
            client_.stop();
            return INVALID_VALUE;
        }

        uint8_t bytes = head[8];
        if (bytes != 2) {
            while (client_.available()) client_.read();
            client_.stop();
            return INVALID_VALUE;
        }

        uint8_t data[2];
        client_.read(data, 2);

        uint16_t raw = (uint16_t)((data[0] << 8) | data[1]);
        // 0xFFFF = Modbus NaN for U16 (SMA, Fronius, SunSpec standard)
        if (raw == 0xFFFF) return INVALID_VALUE;
        return (float)raw;
    }

    // Modbus TCP read (16-bit signed) - for power values when use_32bit=false
    float readRegisterSigned16(uint16_t reg_addr) {
        if (!client_.connected()) return INVALID_VALUE;

        while (client_.available()) client_.read();

        uint8_t adu[12];
        transaction_id_++;

        adu[0] = (transaction_id_ >> 8) & 0xFF;
        adu[1] = transaction_id_ & 0xFF;
        adu[2] = 0; adu[3] = 0;
        adu[4] = 0; adu[5] = 6;
        adu[6] = slave_;
        adu[7] = use_input_registers_ ? 0x04 : 0x03;
        adu[8] = (reg_addr >> 8) & 0xFF;
        adu[9] = reg_addr & 0xFF;
        adu[10] = 0;
        adu[11] = 1;

        client_.write(adu, 12);

        uint32_t start = millis();
        while (client_.available() < 9) {
            if (millis() - start > 2000) {
                LOGW("MODBUS", "Timeout reading reg %d (16s) — closing connection", reg_addr);
                client_.stop();
                return INVALID_VALUE;
            }
            delay(10);
        }

        uint8_t head[9];
        client_.read(head, 9);

        if (head[7] & 0x80) {
            uint8_t err_code = 0;
            if (client_.available()) err_code = client_.read();
            LOGW("MODBUS", "Error FC=0x%02X reg=%d err=0x%02X", head[7], reg_addr, err_code);
            client_.stop();
            return INVALID_VALUE;
        }

        uint8_t bytes = head[8];
        if (bytes != 2) {
            while (client_.available()) client_.read();
            client_.stop();
            return INVALID_VALUE;
        }

        uint8_t data[2];
        client_.read(data, 2);

        int16_t raw = (int16_t)((data[0] << 8) | data[1]);
        // 0x8000 = Modbus NaN for S16 (SMA, SunSpec standard)
        if (raw == (int16_t)0x8000) return INVALID_VALUE;
        return (float)raw;
    }

    // Modbus TCP read (32-bit signed) - for power values when use_32bit=true
    float readRegisterSigned32(uint16_t reg_addr) {
        if (!client_.connected()) return INVALID_VALUE;

        while (client_.available()) client_.read();

        uint8_t adu[12];
        transaction_id_++;

        adu[0] = (transaction_id_ >> 8) & 0xFF;
        adu[1] = transaction_id_ & 0xFF;
        adu[2] = 0; adu[3] = 0;
        adu[4] = 0; adu[5] = 6;
        adu[6] = slave_;
        adu[7] = use_input_registers_ ? 0x04 : 0x03;  // Input or Holding Registers
        adu[8] = (reg_addr >> 8) & 0xFF;
        adu[9] = reg_addr & 0xFF;
        adu[10] = 0;
        adu[11] = 2;

        client_.write(adu, 12);

        uint32_t start = millis();
        while (client_.available() < 9) {
            if (millis() - start > 2000) {
                LOGW("MODBUS", "Timeout reading reg %d (32s) — closing connection", reg_addr);
                client_.stop();
                return INVALID_VALUE;
            }
            delay(10);
        }

        uint8_t head[9];
        client_.read(head, 9);

        if (head[7] & 0x80) {
            uint8_t err_code = 0;
            if (client_.available()) err_code = client_.read();
            LOGW("MODBUS", "Error FC=0x%02X reg=%d err=0x%02X", head[7], reg_addr, err_code);
            client_.stop();
            return INVALID_VALUE;
        }

        uint8_t bytes = head[8];
        if (bytes != 4) {
            while (client_.available()) client_.read();
            client_.stop();
            return INVALID_VALUE;
        }

        uint8_t data[4];
        client_.read(data, 4);

        int32_t raw;
        if (swap_words_) {
            // Little Endian word order (Low word first): data[2:3] are high word, data[0:1] are low word
            raw = (int32_t)(
                (data[2] << 24) |
                (data[3] << 16) |
                (data[0] << 8)  |
                data[1]
            );
        } else {
            // Big Endian word order (High word first): data[0:1] are high word, data[2:3] are low word
            raw = (int32_t)(
                (data[0] << 24) |
                (data[1] << 16) |
                (data[2] << 8)  |
                data[3]
            );
        }

        // 0x80000000 = Modbus NaN for S32 (SMA, Fronius, SunSpec standard)
        if (raw == (int32_t)0x80000000) return INVALID_VALUE;
        return (float)raw;
    }

};

#endif
