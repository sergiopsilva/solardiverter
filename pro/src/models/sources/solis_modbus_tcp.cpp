#include "models/sources/solis_modbus_tcp.h"
#include <Arduino.h>

SolisModbusTCP::SolisModbusTCP(const char* ip, uint16_t port, uint8_t slave_id)
    : ip_(ip), port_(port), slave_id_(slave_id) {}

void SolisModbusTCP::begin() {
    poll();
}

void SolisModbusTCP::loop() {
    uint32_t poll_interval = (consecutive_failures_ >= 3) ? 15000 : 5000;
    if (millis() - last_poll_ < poll_interval) return;
    last_poll_ = millis();
    poll();
}

void SolisModbusTCP::poll() {
    has_error_ = !readRegisters();
    if (!has_error_) {
        computeMaxChargePower();
        consecutive_failures_ = 0;
    } else {
        if (consecutive_failures_ < 255) consecutive_failures_++;
    }
}

bool SolisModbusTCP::readRegisters() {
    if (!client_.connected()) {
        client_.setTimeout(1000);
        if (!client_.connect(ip_, port_)) {
            return false;
        }
    }

    uint8_t response[32];

    // PV Power: 33057-33058 (U32) - Function 0x04 (Input Registers)
    if (sendModbusRequest(33057, 2) && readModbusResponse(response, 9)) {
        data_.pv_power_w = parseU32(&response[3]);
    } else {
        client_.stop();
        return false;
    }

    // Inverter AC Power: 33079-33080 (S32)
    if (sendModbusRequest(33079, 2) && readModbusResponse(response, 9)) {
        data_.inverter_ac_power_w = parseS32(&response[3]);
    }

    // Meter Export Power: 33130-33131 (S32)
    if (sendModbusRequest(33130, 2) && readModbusResponse(response, 9)) {
        data_.meter_export_power_w = parseS32(&response[3]);
    }

    // Battery SOC: 33139 (U16)
    if (sendModbusRequest(33139, 1) && readModbusResponse(response, 7)) {
        data_.battery_soc_pct = parseU16(&response[3]);
    }

    // Battery Power: 33149-33150 (S32)
    if (sendModbusRequest(33149, 2) && readModbusResponse(response, 9)) {
        data_.battery_power_w = parseS32(&response[3]);
    }

    // Battery Voltage: 33133 (U16, scale 0.1V)
    if (sendModbusRequest(33133, 1) && readModbusResponse(response, 7)) {
        data_.battery_voltage_v = parseU16(&response[3]) * 0.1f;
    }

    // Battery Charge Limit: 33143 (U16, scale 0.1A)
    if (sendModbusRequest(33143, 1) && readModbusResponse(response, 7)) {
        data_.batt_charge_limit_a = parseU16(&response[3]) * 0.1f;
    }

    return true;
}

void SolisModbusTCP::computeMaxChargePower() {
    if (data_.battery_voltage_v > 0 && data_.batt_charge_limit_a > 0) {
        data_.max_charge_power_w = data_.battery_voltage_v * data_.batt_charge_limit_a;
    } else {
        data_.max_charge_power_w = 0;
    }
}

bool SolisModbusTCP::sendModbusRequest(uint16_t reg, uint16_t count) {
    // Modbus TCP frame: MBAP Header (7 bytes) + PDU
    uint8_t request[12];
    
    transaction_id_++;
    
    // MBAP Header
    request[0] = (transaction_id_ >> 8) & 0xFF;  // Transaction ID high
    request[1] = transaction_id_ & 0xFF;          // Transaction ID low
    request[2] = 0x00;                            // Protocol ID high
    request[3] = 0x00;                            // Protocol ID low
    request[4] = 0x00;                            // Length high
    request[5] = 0x06;                            // Length low (6 bytes follow)
    request[6] = slave_id_;                       // Unit ID
    
    // PDU - Read Input Registers (0x04)
    request[7] = 0x04;                            // Function code
    request[8] = (reg >> 8) & 0xFF;               // Register high
    request[9] = reg & 0xFF;                      // Register low
    request[10] = (count >> 8) & 0xFF;            // Count high
    request[11] = count & 0xFF;                   // Count low
    
    return client_.write(request, 12) == 12;
}

bool SolisModbusTCP::readModbusResponse(uint8_t* buffer, size_t expected_len) {
    unsigned long start = millis();
    size_t received = 0;
    
    // Read MBAP header first (7 bytes)
    while (received < 7 && millis() - start < 1000) {
        if (client_.available()) {
            buffer[received++] = client_.read();
        }
        yield();
    }
    
    if (received < 7) return false;
    
    // Get PDU length from header
    uint16_t pdu_len = (buffer[4] << 8) | buffer[5];
    size_t total_expected = 6 + pdu_len; // MBAP header (6) + Unit ID + PDU
    
    // Read remaining data
    while (received < total_expected && millis() - start < 1000) {
        if (client_.available()) {
            buffer[received++] = client_.read();
        }
        yield();
    }
    
    // Check for error response
    if (buffer[7] & 0x80) {
        return false; // Exception response
    }
    
    return received >= expected_len;
}

uint32_t SolisModbusTCP::parseU32(const uint8_t* data) {
    uint32_t v = ((uint32_t)data[0] << 24) | 
                 ((uint32_t)data[1] << 16) | 
                 ((uint32_t)data[2] << 8) | 
                 (uint32_t)data[3];
    return (v == 0xFFFFFFFF) ? 0 : v;  // SunSpec U32 NaN
}

int32_t SolisModbusTCP::parseS32(const uint8_t* data) {
    int32_t v = (int32_t)( ((uint32_t)data[0] << 24) | 
                            ((uint32_t)data[1] << 16) | 
                            ((uint32_t)data[2] << 8) | 
                            (uint32_t)data[3] );
    return (v == (int32_t)0x80000000) ? 0 : v;  // SunSpec S32 NaN
}

uint16_t SolisModbusTCP::parseU16(const uint8_t* data) {
    uint16_t v = ((uint16_t)data[0] << 8) | (uint16_t)data[1];
    return (v == 0xFFFF) ? 0 : v;  // SunSpec U16 NaN
}
