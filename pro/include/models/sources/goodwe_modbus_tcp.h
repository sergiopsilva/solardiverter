#ifndef GOODWE_MODBUS_TCP_H
#define GOODWE_MODBUS_TCP_H

#include "models/energy_source.h"
#include <WiFi.h>

/**
 * @brief Integration for GoodWe Inverters via Modbus TCP (Port 502)
 * 
 * Supports ET/EH/BH/BT series and others using the standard GoodWe Register Map.
 * Common Registers (Offset 0):
 * - 35105: PV1 Power (High), 35106 (Low) -> U32
 * - 35109: PV2 Power
 * - 35138: Active Power Pcc (Grid) -> S32
 * - 37007: Battery SOC
 */
class GoodWeModbusTCP : public EnergySource {
public:
    GoodWeModbusTCP(const char* ip, uint16_t port, uint8_t slave_id) 
        : ip_(ip), port_(port), slave_id_(slave_id) {}

    void begin() override {
        Serial.printf("[Source] GoodWe ModbusTCP init: %s:%d (ID: %d)\n", ip_.c_str(), port_, slave_id_);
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
    float getBatteryPower() const override { return battery_power_; } // Reg 37001, S32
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
    const char* getName() const override { return "GoodWe Inverter"; }
    bool hasError() const override { return false; } // TODO: Implement real error detection
    bool isOnline() override { return !hasError(); }

private:
    String ip_;
    uint16_t port_;
    uint8_t slave_id_;
    
    float pv_power_ = 0;
    float grid_power_ = 0;
    float battery_soc_ = 0;
    float battery_power_ = 0;
    
    uint32_t last_poll_ = 0;
    uint8_t consecutive_failures_ = 0;

    void poll() {
        WiFiClient client;
        client.setTimeout(250);
        if (!client.connect(ip_.c_str(), port_, 250)) {
            Serial.println("[GoodWe] Connection failed");
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        // Reset PV power before accumulating PV1 + PV2
        pv_power_ = 0;

        // --- Read Grid Power (Active Power PCC) @ 35138 (2 registers) ---
        // Address 35138 = 0x8942
        if (readRegister(client, 35138, 2)) { 
            // Response: TID(2) PID(2) LEN(2) UID(1) FC(1) BYTES(1) DATA(4)
            // Buffer is already filled by readRegister
            int32_t raw = (buffer_[9] << 24) | (buffer_[10] << 16) | (buffer_[11] << 8) | buffer_[12];
            grid_power_ = (float)raw; 
            // In GoodWe, + means Buy (Import), - means Sell (Export). 
            // SolarDiverter expects: + means Export/Available? No.
            // Let's check system_core convention: "excess_power" is calculated usually as (Solar - Load) or reading Grid Export.
            // Shelly EM: + is Import, - is Export.
            // SolarDiverter Logic: In system_core.cpp, updatePower() calls load_ctrl_.update(solar, grid).
            // load_ctrl usually expects Grid Export to trigger diversion.
            // If GoodWe returns Negative for Export, we are good if we match Shelly logic.
            Serial.printf("[GoodWe] Grid: %.1f W\n", grid_power_);
        }

        // --- Read PV 1 Power @ 35105 (2 registers) ---
        // Address 35105 = 0x8921
        if (readRegister(client, 35105, 2)) {
            uint32_t raw = (buffer_[9] << 24) | (buffer_[10] << 16) | (buffer_[11] << 8) | buffer_[12];
            if (raw == 0xFFFFFFFF) raw = 0;  // SunSpec U32 NaN
            pv_power_ = (float)raw;
        }

        // --- Read PV 2 Power @ 35109 (2 registers) ---
        if (readRegister(client, 35109, 2)) {
            uint32_t raw = (buffer_[9] << 24) | (buffer_[10] << 16) | (buffer_[11] << 8) | buffer_[12];
            if (raw == 0xFFFFFFFF) raw = 0;  // SunSpec U32 NaN
            pv_power_ += (float)raw;
        }
        
        Serial.printf("[GoodWe] Solar Total: %.1f W\n", pv_power_);

        // --- Read Battery SOC @ 37007 (1 register) ---
        // Address 37007 = 0x908F
        if (readRegister(client, 37007, 1)) {
           // Response: ... BYTES(1) DATA(2)
           // 1 Register = 2 bytes
           uint16_t raw = (buffer_[9] << 8) | buffer_[10];
           if (raw == 0xFFFF) raw = 0;  // SunSpec U16 NaN
           battery_soc_ = (float)raw;
           Serial.printf("[GoodWe] Battery SOC: %.0f %%\n", battery_soc_);
        }

        // --- Read Battery Power @ 37001 (2 registers, S32) ---
        // Address 37001 = 0x9089
        // Convention: Positive = charging, Negative = discharging
        // This matches our internal convention, no sign inversion needed
        if (readRegister(client, 37001, 2)) {
           int32_t raw = (int32_t)((buffer_[9] << 24) | (buffer_[10] << 16) | (buffer_[11] << 8) | buffer_[12]);
           if (raw == (int32_t)0x80000000) raw = 0;  // SunSpec S32 NaN
           battery_power_ = (float)raw;
           Serial.printf("[GoodWe] Battery Power: %.0f W\n", battery_power_);
        }

        consecutive_failures_ = 0;
        client.stop();
    }

    uint8_t buffer_[256];
    uint16_t transaction_id_ = 0;

    bool readRegister(WiFiClient& client, uint16_t start_addr, uint16_t count) {
        // Modbus TCP Header (7 bytes) + PDU (5 bytes)
        // Transaction ID (2) | Protocol (2) | Length (2) | Unit (1) | Func (1) | Start (2) | Count (2)
        
        transaction_id_++;
        uint8_t frame[] = {
            (uint8_t)(transaction_id_ >> 8), (uint8_t)(transaction_id_ & 0xFF), // TID
            0x00, 0x00, // Protocol (Modbus)
            0x00, 0x06, // Length (6 bytes following)
            slave_id_,  // Unit ID
            0x03,       // Func (Read Holding)
            (uint8_t)(start_addr >> 8), (uint8_t)(start_addr & 0xFF),
            (uint8_t)(count >> 8), (uint8_t)(count & 0xFF)
        };
        
        client.write(frame, sizeof(frame));
        
        // Wait for full response: header (9 bytes) + data (count * 2 bytes)
        int expected = 9 + count * 2;
        unsigned long start = millis();
        while (client.available() < expected) {
            if (millis() - start > 500) return false;
            yield();
        }
        
        // Read everything
        int len = client.read(buffer_, sizeof(buffer_));
        
        // Basic validation
        if (len < 9) return false;
        if (buffer_[7] != 0x03) return false; // Function code error?
        
        return true;
    }
};

#endif
