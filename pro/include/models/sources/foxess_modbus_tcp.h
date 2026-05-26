#ifndef FOXESS_MODBUS_TCP_H
#define FOXESS_MODBUS_TCP_H

#include "models/energy_source.h"
#include <WiFi.h>

/**
 * @brief FoxESS Inverter Modbus TCP Integration (H1/H3/AC Series)
 * 
 * Connection:
 * - Default Port: 502
 * - Default Slave ID: 247 (FoxESS specific!)
 * - Register Type: Holding Registers (0x03) for LAN/TCP
 * 
 * Registers (H1/H3 via LAN):
 * - PV1 Power:      31002 (S16, scale 0.001 kW)
 * - PV2 Power:      31005 (S16, scale 0.001 kW)
 * - Grid CT:        31014 (S16, scale 0.001 kW) - +export/-import
 * - Battery Power:  31022 (S16, scale 0.001 kW) - +discharge/-charge
 * - Battery SOC:    31024 (S16, %)
 * 
 * Sign Convention Mapping:
 * - FoxESS Grid: +export, -import  →  SolarDiverter: +import, -export (INVERT)
 * - FoxESS Batt: +discharge, -charge  →  SolarDiverter: +charge, -discharge (INVERT)
 * 
 * Note: FoxESS Manager firmware v1.70+ may have disabled direct LAN Modbus.
 * RS485 adapter may be required for newer firmwares.
 * 
 * Sources:
 * - https://github.com/nathanmarlor/foxess_modbus
 * - https://github.com/StealthChesnut/HA-FoxESS-Modbus
 */
class FoxEssModbusTCP : public EnergySource {
public:
    FoxEssModbusTCP(const char* ip, uint16_t port = 502, uint8_t slave_id = 247) 
        : ip_(ip), port_(port), slave_id_(slave_id) {}

    void begin() override {
        Serial.printf("[FoxESS] Init: %s:%d (Slave %d)\n", ip_.c_str(), port_, slave_id_);
    }

    void loop() override {
        uint32_t poll_interval = (consecutive_failures_ >= 3) ? 15000 : 5000;
        if (millis() - last_poll_ < poll_interval) return;
        last_poll_ = millis();
        poll();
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
    
    const char* getName() const override { return "FoxESS H1/H3"; }
    bool hasError() const override { return has_error_; }
    bool isOnline() override { return !has_error_; }

private:
    String ip_;
    uint16_t port_;
    uint8_t slave_id_;
    
    float pv_power_ = 0;
    float grid_power_ = 0;
    float battery_soc_ = 0;
    float battery_power_ = 0;
    bool has_error_ = true;
    
    uint32_t last_poll_ = 0;
    uint16_t transaction_id_ = 0;
    uint8_t buffer_[64];
    uint8_t consecutive_failures_ = 0;

    void poll() {
        WiFiClient client;
        client.setTimeout(1000);

        if (!client.connect(ip_.c_str(), port_, 500)) {  // 500ms connect timeout
            Serial.println("[FoxESS] Connection failed");
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        // Read registers 31000-31030 (31 registers) - covers all needed data
        // Using Holding Registers (Function 0x03)
        if (!readHoldingRegisters(client, 31000, 31)) {
            Serial.println("[FoxESS] Read failed");
            client.stop();
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        // Parse response data
        // Data starts at buffer_[9], each register is 2 bytes
        auto readS16 = [&](uint16_t reg) -> int16_t {
            size_t offset = 9 + (reg - 31000) * 2;
            int16_t v = (int16_t)((buffer_[offset] << 8) | buffer_[offset + 1]);
            return (v == (int16_t)0x8000) ? 0 : v;  // 0x8000 = SunSpec S16 NaN
        };
        auto readU16 = [&](uint16_t reg) -> uint16_t {
            size_t offset = 9 + (reg - 31000) * 2;
            uint16_t v = (uint16_t)((buffer_[offset] << 8) | buffer_[offset + 1]);
            return (v == 0xFFFF) ? 0 : v;  // 0xFFFF = SunSpec U16 NaN
        };

        // PV1 Power (31002) + PV2 Power (31005) - scale 0.001 kW = raw value in W
        int16_t pv1_raw = readS16(31002);
        int16_t pv2_raw = readS16(31005);
        pv_power_ = (float)(pv1_raw + pv2_raw);  // Both should be positive

        // Grid CT (31014) - scale 0.001 kW
        // FoxESS: +export, -import → Invert for SolarDiverter: +import, -export
        int16_t grid_raw = readS16(31014);
        grid_power_ = -(float)grid_raw;  // INVERT: our convention is +import/-export

        // Battery Power (31022) - scale 0.001 kW
        // FoxESS: +discharge, -charge → Invert for SolarDiverter: +charge, -discharge
        int16_t batt_raw = readS16(31022);
        battery_power_ = -(float)batt_raw;  // INVERT: our convention is +charge/-discharge

        // Battery SOC (31024) - 0-100%
        uint16_t soc_raw = readU16(31024);
        battery_soc_ = (float)soc_raw;

        has_error_ = false;
        consecutive_failures_ = 0;
        Serial.printf("[FoxESS] Grid:%.0fW PV:%.0fW Batt:%.0fW SOC:%.0f%%\n",
                      grid_power_, pv_power_, battery_power_, battery_soc_);

        client.stop();
    }

    bool readHoldingRegisters(WiFiClient& client, uint16_t start_addr, uint16_t count) {
        // Modbus TCP: TID(2) + PID(2) + LEN(2) + UID(1) + FC(1) + START(2) + COUNT(2)
        transaction_id_++;
        
        uint8_t frame[] = {
            (uint8_t)(transaction_id_ >> 8), (uint8_t)(transaction_id_ & 0xFF),
            0x00, 0x00,             // Protocol ID
            0x00, 0x06,             // Length
            slave_id_,              // Unit ID (247 for FoxESS)
            0x03,                   // Function Code: Read Holding Registers
            (uint8_t)(start_addr >> 8), (uint8_t)(start_addr & 0xFF),
            (uint8_t)(count >> 8), (uint8_t)(count & 0xFF)
        };
        
        client.write(frame, sizeof(frame));
        
        // Wait for response: 9 byte header + count*2 data bytes
        size_t expected = 9 + count * 2;
        unsigned long start = millis();
        while (client.available() < (int)expected) {
            if (millis() - start > 1000) {
                Serial.println("[FoxESS] Timeout");
                return false;
            }
            delay(10);
        }
        
        int len = client.read(buffer_, sizeof(buffer_));
        
        // Validate
        if (len < 9) return false;
        if (buffer_[7] != 0x03) {
            Serial.printf("[FoxESS] Error response: 0x%02X\n", buffer_[7]);
            return false;
        }
        
        return true;
    }
};

#endif
