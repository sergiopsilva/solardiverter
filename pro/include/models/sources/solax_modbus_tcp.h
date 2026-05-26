#ifndef SOLAX_MODBUS_TCP_H
#define SOLAX_MODBUS_TCP_H

#include "models/energy_source.h"
#include <WiFi.h>

/**
 * @brief Integration for Solax Inverters via Modbus TCP
 * 
 * Supports X1/X3 Hybrid and PV-only inverters via WiFi dongle.
 * 
 * **IMPORTANT: Grid Power Calculation**
 * This integration reads `measured_power` (feedin_power) directly from the meter.
 * This is the CORRECT value to use for excess calculation because:
 * - Positive = Importing from grid
 * - Negative = Exporting to grid (this is the excess!)
 * 
 * The SolarDiverter uses: excess_power = -grid_power
 * So when Solax reports -2000W (exporting), we get excess = 2000W ✓
 * 
 * **Known Issue Fixed:**
 * FreeDS bug: When battery is 100% and stops charging, it calculated
 * excess = solar - battery_charge = solar - 0, ignoring grid export.
 * We avoid this by reading the meter directly.
 * 
 * Registers (Input Registers 0x04) based on the community mapping/shared Solax KB:
 * - 0x000A (10): PV1 PowerDC (U16, W)
 * - 0x000B (11): PV2 PowerDC (U16, W)
 * - 0x0016 (22): Battery charge/discharge power (S16, W, + = charge)
 * - 0x001C (28): Battery SOC (U16, %)
 * - 0x0046 (70): FeedInPower (S16, W, + = export, - = import)
 * 
 * Gen2/Gen3/Gen4 may have different register maps - adjust if needed.
 */
class SolaxModbusTCP : public EnergySource {
public:
    SolaxModbusTCP(const char* ip, uint16_t port, uint8_t slave_id) 
        : ip_(ip), port_(port), slave_id_(slave_id) {}

    void begin() override {
        Serial.printf("[Source] Solax ModbusTCP init: %s:%d (ID: %d)\n", ip_.c_str(), port_, slave_id_);
    }

    void loop() override {
        uint32_t poll_interval = (consecutive_failures_ >= 3) ? 15000 : 5000;
        if (millis() - last_poll_ > poll_interval) {
            last_poll_ = millis();
            poll();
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
            .has_soc = true,
            .has_ess_power = true,
            .has_max_charge_power = false
        };
    }
    const char* getName() const override { return "Solax TCP"; }
    bool hasError() const override { return has_error_; }
    bool isOnline() override { return !hasError(); }

private:
    String ip_;
    uint16_t port_;
    uint8_t slave_id_;
    
    float pv_power_ = 0;
    float grid_power_ = 0;
    float battery_soc_ = 0;
    float battery_power_ = 0;
    bool has_error_ = false;
    
    uint32_t last_poll_ = 0;
    uint8_t buffer_[256];  // Enough room for larger register windows
    uint16_t transaction_id_ = 0;
    uint8_t consecutive_failures_ = 0;

    void poll() {
        WiFiClient client;
        client.setTimeout(2000);

        if (!client.connect(ip_.c_str(), port_, 500)) {  // 500ms connect timeout
            Serial.println("[Solax] TCP Connection failed");
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        bool success = true;
        
        // Block 1: Registers 0x0000 - 0x001F (PV + battery — 32 regs, smaller to avoid dongle timeouts)
        const uint16_t base_block0 = 0x0000;
        const uint16_t count_block0 = 0x0020; // 32 registers
        if (readInputRegisters(client, base_block0, count_block0)) {
            auto readU16 = [&](uint16_t reg) -> uint16_t {
                if (reg < base_block0 || reg >= (base_block0 + count_block0)) return 0;
                size_t idx = 9 + (reg - base_block0) * 2;
                uint16_t v = (uint16_t)((buffer_[idx] << 8) | buffer_[idx + 1]);
                return (v == 0xFFFF) ? 0 : v;  // SunSpec U16 NaN
            };
            auto readS16 = [&](uint16_t reg) -> int16_t {
                int16_t v = (int16_t)readU16(reg);
                return (v == (int16_t)0x8000) ? 0 : v;  // SunSpec S16 NaN
            };

            uint16_t pv1_raw = readU16(0x000A);
            uint16_t pv2_raw = readU16(0x000B);
            pv_power_ = static_cast<float>(pv1_raw + pv2_raw);

            int16_t batt_power_raw = readS16(0x0016);
            battery_power_ = static_cast<float>(batt_power_raw);

            uint16_t soc_raw = readU16(0x001C);
            battery_soc_ = static_cast<float>(soc_raw);

            has_error_ = false;
        } else {
            success = false;
        }

        delay(50); // Small gap between requests — Solax dongles need breathing room

        // Block 2: Feed-in power (register 0x0046)
        const uint16_t base_block1 = 0x0046;
        const uint16_t count_block1 = 0x0002; // Feed-in + spare
        if (success && readInputRegisters(client, base_block1, count_block1)) {
            auto readS16 = [&](uint16_t reg) -> int16_t {
                if (reg < base_block1 || reg >= (base_block1 + count_block1)) return 0;
                size_t idx = 9 + (reg - base_block1) * 2;
                int16_t v = (int16_t)((buffer_[idx] << 8) | buffer_[idx + 1]);
                return (v == (int16_t)0x8000) ? 0 : v;  // SunSpec S16 NaN
            };

            int16_t feed_raw = readS16(0x0046);
            grid_power_ = -static_cast<float>(feed_raw);
        } else {
            success = false;
        }

        if (!success) {
            Serial.println("[Solax] Read failed");
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
        } else {
            consecutive_failures_ = 0;
            Serial.printf("[Solax] Grid: %.0fW, PV: %.0fW, Batt: %.0fW, SOC: %.0f%%\n",
                grid_power_, pv_power_, battery_power_, battery_soc_);
        }
        client.stop();
    }

    bool readInputRegisters(WiFiClient& client, uint16_t start_addr, uint16_t count) {
        // Modbus TCP: TID(2) + PID(2) + LEN(2) + UID(1) + FC(1) + START(2) + COUNT(2)
        transaction_id_++;
        
        uint8_t frame[] = {
            (uint8_t)(transaction_id_ >> 8), (uint8_t)(transaction_id_ & 0xFF), // TID
            0x00, 0x00,             // Protocol ID (Modbus)
            0x00, 0x06,             // Length (6 bytes follow)
            slave_id_,              // Unit ID
            0x04,                   // Function Code: Read Input Registers
            (uint8_t)(start_addr >> 8), (uint8_t)(start_addr & 0xFF),
            (uint8_t)(count >> 8), (uint8_t)(count & 0xFF)
        };
        
        client.write(frame, sizeof(frame));
        
        // Wait for response (9 byte header + count*2 data bytes)
        unsigned long start = millis();
        size_t expected = 9 + count * 2;
        while (client.available() < (int)expected) {
            if (millis() - start > 2000) {
                Serial.printf("[Solax] Timeout waiting for response (got %d/%d bytes)\n", client.available(), (int)expected);
                return false;
            }
            yield();
            delay(5);
        }
        
        size_t max_read = (expected < sizeof(buffer_)) ? expected : sizeof(buffer_);
        int len = client.read(buffer_, max_read);
        
        // Validate response
        if (len < 9) return false;
        if (buffer_[7] != 0x04) {
            Serial.printf("[Solax] Unexpected function code: 0x%02X\n", buffer_[7]);
            return false;
        }
        
        return true;
    }
};

#endif
