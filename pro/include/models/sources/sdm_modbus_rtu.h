#pragma once
/**
 * @file sdm_modbus_rtu.h
 * @brief SDM120/SDM220/SDM630/DDS238 Modbus RTU energy meter source
 * 
 * Compatible with popular energy meters:
 * - Eastron SDM120, SDM220, SDM230, SDM630
 * - Hiking DDS238-2
 * - And compatible clones
 * 
 * Uses Modbus RTU over RS485 (HardwareSerial)
 * Input Registers (Function 0x04), Float32 IEEE 754
 * 
 * SDM120 Register Map:
 * 0x0000 (0): Voltage (V) - Float32
 * 0x0006 (6): Current (A) - Float32
 * 0x000C (12): Active Power (W) - Float32
 * 0x0012 (18): Apparent Power (VA) - Float32
 * 0x0018 (24): Reactive Power (VAR) - Float32
 * 0x001E (30): Power Factor - Float32
 * 0x0046 (70): Frequency (Hz) - Float32
 * 0x0048 (72): Import Active Energy (kWh) - Float32
 * 0x004A (74): Export Active Energy (kWh) - Float32
 * 0x0156 (342): Total Active Energy (kWh) - Float32
 */

#include "models/energy_source.h"
#include <HardwareSerial.h>
#include <ArduinoJson.h>

class SdmModbusRtuSource : public EnergySource {
    float getMaxBatteryChargePowerW() const override {
        return 0.0f;
    }

    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power = false,
            .has_soc = false,
            .has_ess_power = false,
            .has_max_charge_power = false
        };
    }
public:
    SdmModbusRtuSource(HardwareSerial& serial, uint8_t slaveId = 1, 
                        int8_t rxPin = 16, int8_t txPin = 17, int8_t dePin = -1)
        : serial_(serial), slaveId_(slaveId), 
          rxPin_(rxPin), txPin_(txPin), dePin_(dePin) {
    }

    void begin() override {
        serial_.begin(9600, SERIAL_8N1, rxPin_, txPin_);
        if (dePin_ >= 0) {
            pinMode(dePin_, OUTPUT);
            digitalWrite(dePin_, LOW); // RX mode
        }
        delay(100);
        loop();
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 1000;
        if (millis() - lastPoll_ < interval) return;
        lastPoll_ = millis();

        // Read Active Power (register 0x000C = 12)
        float power = readFloat32(0x000C);
        if (isnan(power)) {
            online_ = false;
            consecutive_failures_++;
            return;
        }
        activePower_ = power;
        
        // Read Voltage (register 0x0000)
        float voltage = readFloat32(0x0000);
        if (!isnan(voltage)) voltage_ = voltage;
        
        // Read Current (register 0x0006)
        float current = readFloat32(0x0006);
        if (!isnan(current)) current_ = current;
        
        // Read Power Factor (register 0x001E)
        float pf = readFloat32(0x001E);
        if (!isnan(pf)) powerFactor_ = pf;
        
        // Read Import Energy (register 0x0048)
        float importE = readFloat32(0x0048);
        if (!isnan(importE)) importEnergy_ = importE;
        
        // Read Export Energy (register 0x004A)
        float exportE = readFloat32(0x004A);
        if (!isnan(exportE)) exportEnergy_ = exportE;

        online_ = true;
        consecutive_failures_ = 0;
    }

    float getPvPower() const override {
        return 0; // Meter only
    }

    float getGridPower() const override {
        return activePower_;
    }

    float getBatterySOC() const override {
        return 0; // No battery
    }

    float getBatteryPower() const override {
        return 0; // No battery
    }

    const char* getName() const override {
        return "SDM120/DDS238";
    }

    bool hasError() const override {
        return !online_;
    }

    bool isOnline() override {
        return online_;
    }

private:
    HardwareSerial& serial_;
    uint8_t slaveId_;
    int8_t rxPin_;
    int8_t txPin_;
    int8_t dePin_;
    
    unsigned long lastPoll_ = 0;
    bool online_ = false;
    uint8_t consecutive_failures_ = 0;
    
    float activePower_ = 0;
    float voltage_ = 0;
    float current_ = 0;
    float powerFactor_ = 0;
    float importEnergy_ = 0;
    float exportEnergy_ = 0;

    void setDe(bool tx) {
        if (dePin_ >= 0) {
            digitalWrite(dePin_, tx ? HIGH : LOW);
        }
    }

    // Calculate Modbus CRC16
    uint16_t calculateCrc(uint8_t* data, uint8_t len) {
        uint16_t crc = 0xFFFF;
        for (uint8_t i = 0; i < len; i++) {
            crc ^= data[i];
            for (uint8_t j = 0; j < 8; j++) {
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

    // Read Float32 from input register (function 0x04)
    float readFloat32(uint16_t regAddress) {
        uint8_t request[8];
        request[0] = slaveId_;
        request[1] = 0x04;  // Read Input Registers
        request[2] = (regAddress >> 8) & 0xFF;
        request[3] = regAddress & 0xFF;
        request[4] = 0x00;  // Number of registers (high)
        request[5] = 0x02;  // Number of registers (low) - 2 for Float32
        
        uint16_t crc = calculateCrc(request, 6);
        request[6] = crc & 0xFF;
        request[7] = (crc >> 8) & 0xFF;
        
        // Clear RX buffer
        while (serial_.available()) serial_.read();
        
        // Send request
        setDe(true);
        serial_.write(request, 8);
        serial_.flush();
        setDe(false);
        
        // Wait for response (timeout 500ms)
        unsigned long start = millis();
        while (serial_.available() < 9) {
            if (millis() - start > 500) {
                return NAN;
            }
            delay(1);
        }
        
        // Read response: [slave][func][bytecount][data0][data1][data2][data3][crcL][crcH]
        uint8_t response[9];
        for (int i = 0; i < 9; i++) {
            response[i] = serial_.read();
        }
        
        // Verify response
        if (response[0] != slaveId_ || response[1] != 0x04 || response[2] != 4) {
            return NAN;
        }
        
        // Check CRC
        uint16_t responseCrc = calculateCrc(response, 7);
        uint16_t receivedCrc = response[7] | (response[8] << 8);
        if (responseCrc != receivedCrc) {
            return NAN;
        }
        
        // Convert to Float32 (Big Endian, AB CD order)
        // SDM meters use Big Endian word order
        union {
            uint32_t u;
            float f;
        } conv;
        
        conv.u = ((uint32_t)response[3] << 24) | 
                 ((uint32_t)response[4] << 16) |
                 ((uint32_t)response[5] << 8) | 
                 (uint32_t)response[6];
        
        return conv.f;
    }
};
