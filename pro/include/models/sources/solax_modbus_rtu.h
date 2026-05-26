#ifndef SOLAX_MODBUS_RTU_H
#define SOLAX_MODBUS_RTU_H

#include "models/energy_source.h"
#include <HardwareSerial.h>

/**
 * @brief Integration for Solax Inverters via Modbus RTU (RS485)
 * 
 * Supports X1/X3 Hybrid and PV-only inverters via RS485 connection.
 * Uses Serial2 on ESP32 (GPIO16 RX, GPIO17 TX by default).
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
 * Registers (Input Registers 0x04):
 * - 0x0000 (0): Grid Voltage (U16, 0.1V)
 * - 0x0006 (6): Battery Voltage (U16, 0.1V)
 * - 0x000A (10): Measured Power / Feedin Power (S16, W) - GRID METER
 * - 0x000B (11): PV1 Power (U16, W)
 * - 0x000C (12): PV2 Power (U16, W)  
 * - 0x0015 (21): Battery Power (S16, W) - +charge/-discharge
 * - 0x001C (28): Battery SOC (U16, %)
 * 
 * Wiring:
 * - GPIO16 (RX2) -> RS485 converter RO
 * - GPIO17 (TX2) -> RS485 converter DI
 * - Optional: GPIO4 -> RS485 converter DE/RE (direction control)
 */
class SolaxModbusRTU : public EnergySource {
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
public:
    SolaxModbusRTU(uint8_t slave_id, int8_t rx_pin = 16, int8_t tx_pin = 17, int8_t de_pin = -1) 
        : slave_id_(slave_id), rx_pin_(rx_pin), tx_pin_(tx_pin), de_pin_(de_pin) {}

    void begin() override {
        Serial.printf("[Source] Solax ModbusRTU init (ID: %d, RX:%d, TX:%d)\n", slave_id_, rx_pin_, tx_pin_);
        
        // Initialize Serial2 for RS485
        Serial2.begin(9600, SERIAL_8N1, rx_pin_, tx_pin_);
        
        // Setup DE/RE pin if used
        if (de_pin_ >= 0) {
            pinMode(de_pin_, OUTPUT);
            digitalWrite(de_pin_, LOW); // Receive mode
        }
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 5000;
        if (millis() - last_poll_ > interval) {
            last_poll_ = millis();
            poll();
        }
    }

    float getPvPower() const override { return pv_power_; }
    float getGridPower() const override { return grid_power_; }
    float getBatterySOC() const override { return battery_soc_; }
    float getBatteryPower() const override { return battery_power_; }
    const char* getName() const override { return "Solax RTU"; }
    bool hasError() const override { return has_error_; }

private:
    uint8_t slave_id_;
    int8_t rx_pin_;
    int8_t tx_pin_;
    int8_t de_pin_;
    
    float pv_power_ = 0;
    float grid_power_ = 0;
    float battery_soc_ = 0;
    float battery_power_ = 0;
    bool has_error_ = false;
    uint8_t consecutive_failures_ = 0;
    
    uint32_t last_poll_ = 0;
    uint8_t buffer_[128];

    void poll() {
        // Read input registers 0x0000 to 0x001F (32 registers)
        // RTU Response: ADDR(1) + FC(1) + BYTES(1) + DATA(64) + CRC(2) = 69 bytes
        if (readInputRegisters(0x0000, 32)) {
            // Parse response data
            // Data starts at buffer_[3], each register is 2 bytes
            // Register N is at offset 3 + (N * 2)
            
            // Register 10 (0x0A): Measured Power / Feedin (S16) - GRID METER
            // Offset: 3 + (10 * 2) = 23
            int16_t measured_raw = (int16_t)((buffer_[23] << 8) | buffer_[24]);
            grid_power_ = (float)measured_raw;
            
            // Register 11 (0x0B): PV1 Power (U16)
            // Offset: 3 + (11 * 2) = 25
            uint16_t pv1_raw = (buffer_[25] << 8) | buffer_[26];
            
            // Register 12 (0x0C): PV2 Power (U16)
            // Offset: 3 + (12 * 2) = 27
            uint16_t pv2_raw = (buffer_[27] << 8) | buffer_[28];
            pv_power_ = (float)(pv1_raw + pv2_raw);
            
            // Register 21 (0x15): Battery Power (S16)
            // Solax convention: Positive = charge, Negative = discharge
            // Our convention: Positive = charge, Negative = discharge
            // No inversion needed - conventions match!
            // Offset: 3 + (21 * 2) = 45
            int16_t batt_power_raw = (int16_t)((buffer_[45] << 8) | buffer_[46]);
            battery_power_ = (float)batt_power_raw;
            
            // Register 28 (0x1C): Battery SOC (U16, %)
            // Offset: 3 + (28 * 2) = 59
            uint16_t soc_raw = (buffer_[59] << 8) | buffer_[60];
            battery_soc_ = (float)soc_raw;
            
            Serial.printf("[Solax RTU] Grid: %.0fW, PV: %.0fW, Batt: %.0fW, SOC: %.0f%%\n",
                grid_power_, pv_power_, battery_power_, battery_soc_);
            has_error_ = false;
            consecutive_failures_ = 0;
        } else {
            Serial.println("[Solax RTU] Read failed");
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
        }
    }

    bool readInputRegisters(uint16_t start_addr, uint16_t count) {
        // Modbus RTU frame: ADDR(1) + FC(1) + START(2) + COUNT(2) + CRC(2)
        uint8_t frame[8];
        frame[0] = slave_id_;
        frame[1] = 0x04; // Read Input Registers
        frame[2] = (start_addr >> 8) & 0xFF;
        frame[3] = start_addr & 0xFF;
        frame[4] = (count >> 8) & 0xFF;
        frame[5] = count & 0xFF;
        
        uint16_t crc = calculateCRC(frame, 6);
        frame[6] = crc & 0xFF;        // CRC Low
        frame[7] = (crc >> 8) & 0xFF; // CRC High
        
        // Set to transmit mode
        if (de_pin_ >= 0) digitalWrite(de_pin_, HIGH);
        
        // Clear RX buffer
        while (Serial2.available()) Serial2.read();
        
        // Send request
        Serial2.write(frame, 8);
        Serial2.flush(); // Wait for TX complete
        
        // Set to receive mode
        if (de_pin_ >= 0) digitalWrite(de_pin_, LOW);
        
        // Wait for response: ADDR(1) + FC(1) + BYTES(1) + DATA(count*2) + CRC(2)
        size_t expected = 5 + count * 2;
        unsigned long start = millis();
        
        while (Serial2.available() < (int)expected) {
            if (millis() - start > 2000) {
                Serial.println("[Solax RTU] Timeout");
                return false;
            }
            yield();
            delay(1);
        }
        
        int len = Serial2.readBytes(buffer_, expected);
        
        // Validate response
        if (len < 5) return false;
        if (buffer_[0] != slave_id_) {
            Serial.printf("[Solax RTU] Wrong slave ID: %d\n", buffer_[0]);
            return false;
        }
        if (buffer_[1] != 0x04) {
            Serial.printf("[Solax RTU] Error response: 0x%02X\n", buffer_[1]);
            return false;
        }
        
        // Verify CRC
        uint16_t recv_crc = buffer_[len - 2] | (buffer_[len - 1] << 8);
        uint16_t calc_crc = calculateCRC(buffer_, len - 2);
        if (recv_crc != calc_crc) {
            Serial.printf("[Solax RTU] CRC error: recv=0x%04X calc=0x%04X\n", recv_crc, calc_crc);
            return false;
        }
        
        return true;
    }

    uint16_t calculateCRC(uint8_t* data, size_t len) {
        uint16_t crc = 0xFFFF;
        for (size_t i = 0; i < len; i++) {
            crc ^= data[i];
            for (int j = 0; j < 8; j++) {
                if (crc & 0x0001) {
                    crc >>= 1;
                    crc ^= 0xA001;
                } else {
                    crc >>= 1;
                }
            }
        }
        return crc;
    }
};

#endif
