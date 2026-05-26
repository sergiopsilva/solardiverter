#ifndef GROWATT_MODBUS_TCP_H
#define GROWATT_MODBUS_TCP_H

#include "models/energy_source.h"
#include <WiFi.h>

/**
 * @brief Growatt Inverter Modbus TCP Integration (GEN3: SPH/SPA Series)
 * 
 * Connection:
 * - Default Port: 502
 * - Default Slave ID: 1
 * - Register Type: Input Registers (0x04)
 * - Note: Requires ShineLink or RS485-to-TCP gateway for Modbus TCP
 * 
 * Registers (GEN3 - SPH/SPA 3-10kW Hybrids):
 * - PV Power Total:     1-2   (U32, scale 0.1 W)
 * - Batt Discharge:     1009-1010 (U32, scale 0.1 W)
 * - Batt Charge:        1011-1012 (U32, scale 0.1 W)
 * - Battery SOC:        1014  (U16, %)
 * - Grid Export Power:  1023-1024 (S32, scale 0.1 W) - +export/-import
 * 
 * Sign Convention Mapping:
 * - Growatt Grid: +export, -import  →  SolarDiverter: +import, -export (INVERT)
 * - Battery: charge - discharge → +charge/-discharge (matches our convention)
 * 
 * Sources:
 * - https://github.com/wills106/homeassistant-solax-modbus (plugin_growatt.py)
 * - https://github.com/johanmeijer/grott
 */
class GrowattModbusTCP : public EnergySource {
public:
    GrowattModbusTCP(const char* ip, uint16_t port = 502, uint8_t slave_id = 1) 
        : ip_(ip), port_(port), slave_id_(slave_id) {}

    void begin() override {
        Serial.printf("[Growatt] Init: %s:%d (Slave %d)\n", ip_.c_str(), port_, slave_id_);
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
    
    const char* getName() const override { return "Growatt SPH/SPA"; }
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
    uint8_t buffer_[128];
    uint8_t consecutive_failures_ = 0;

    void poll() {
        WiFiClient client;
        client.setTimeout(1000);

        if (!client.connect(ip_.c_str(), port_, 500)) {  // 500ms connect timeout
            Serial.println("[Growatt] Connection failed");
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }

        bool success = true;

        // Read registers 0-20 (covers PV power 1-2)
        if (readInputRegisters(client, 0, 20)) {
            // PV Power Total: registers 1-2 (U32, scale 0.1)
            uint32_t pv_raw = parseU32(9 + 1*2);  // offset 9 + reg*2
            pv_power_ = pv_raw * 0.1f;
        } else {
            success = false;
        }

        // Read registers 1008-1030 (covers battery and grid data)
        if (success && readInputRegisters(client, 1008, 23)) {
            // Battery Discharge: 1009-1010 (U32, scale 0.1)
            uint32_t discharge_raw = parseU32(9 + 1*2);  // reg 1009 = offset 1
            float discharge = discharge_raw * 0.1f;
            
            // Battery Charge: 1011-1012 (U32, scale 0.1)
            uint32_t charge_raw = parseU32(9 + 3*2);  // reg 1011 = offset 3
            float charge = charge_raw * 0.1f;
            
            // Battery Power: +charge/-discharge (our convention)
            battery_power_ = charge - discharge;
            
            // Battery SOC: 1014 (U16)
            uint16_t soc_raw = parseU16(9 + 6*2);  // reg 1014 = offset 6
            battery_soc_ = (float)soc_raw;
            
            // Grid Power: 1023-1024 (S32, scale 0.1)
            // Growatt: +export/-import → Invert for SolarDiverter: +import/-export
            int32_t grid_raw = parseS32(9 + 15*2);  // reg 1023 = offset 15
            grid_power_ = -(grid_raw * 0.1f);  // INVERT
        } else {
            success = false;
        }

        client.stop();

        if (success) {
            has_error_ = false;
            consecutive_failures_ = 0;
            Serial.printf("[Growatt] Grid:%.0fW PV:%.0fW Batt:%.0fW SOC:%.0f%%\n",
                          grid_power_, pv_power_, battery_power_, battery_soc_);
        } else {
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            Serial.println("[Growatt] Read failed");
        }
    }

    bool readInputRegisters(WiFiClient& client, uint16_t start_addr, uint16_t count) {
        // Modbus TCP: TID(2) + PID(2) + LEN(2) + UID(1) + FC(1) + START(2) + COUNT(2)
        transaction_id_++;
        
        uint8_t frame[] = {
            (uint8_t)(transaction_id_ >> 8), (uint8_t)(transaction_id_ & 0xFF),
            0x00, 0x00,             // Protocol ID
            0x00, 0x06,             // Length
            slave_id_,              // Unit ID
            0x04,                   // Function Code: Read Input Registers
            (uint8_t)(start_addr >> 8), (uint8_t)(start_addr & 0xFF),
            (uint8_t)(count >> 8), (uint8_t)(count & 0xFF)
        };
        
        client.write(frame, sizeof(frame));
        
        // Wait for response: 9 byte header + count*2 data bytes
        size_t expected = 9 + count * 2;
        unsigned long start = millis();
        while (client.available() < (int)expected) {
            if (millis() - start > 1000) {
                Serial.println("[Growatt] Timeout");
                return false;
            }
            delay(10);
        }
        
        size_t max_read = (expected < sizeof(buffer_)) ? expected : sizeof(buffer_);
        int len = client.read(buffer_, max_read);
        
        // Validate
        if (len < 9) return false;
        if (buffer_[7] != 0x04) {
            Serial.printf("[Growatt] Error response: 0x%02X\n", buffer_[7]);
            return false;
        }
        
        return true;
    }

    uint32_t parseU32(size_t offset) {
        uint32_t v = ((uint32_t)buffer_[offset] << 24) |
               ((uint32_t)buffer_[offset + 1] << 16) |
               ((uint32_t)buffer_[offset + 2] << 8) |
               (uint32_t)buffer_[offset + 3];
        return (v == 0xFFFFFFFF) ? 0 : v;  // SunSpec U32 NaN
    }

    int32_t parseS32(size_t offset) {
        int32_t v = (int32_t)( ((uint32_t)buffer_[offset] << 24) |
               ((uint32_t)buffer_[offset + 1] << 16) |
               ((uint32_t)buffer_[offset + 2] << 8) |
               (uint32_t)buffer_[offset + 3] );
        return (v == (int32_t)0x80000000) ? 0 : v;  // SunSpec S32 NaN
    }

    uint16_t parseU16(size_t offset) {
        uint16_t v = ((uint16_t)buffer_[offset] << 8) | (uint16_t)buffer_[offset + 1];
        return (v == 0xFFFF) ? 0 : v;  // SunSpec U16 NaN
    }
};

#endif
