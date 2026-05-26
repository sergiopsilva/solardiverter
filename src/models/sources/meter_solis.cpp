#include "models/sources/meter_solis.h"
#include <Arduino.h>

SolisEnergySource::SolisEnergySource(HardwareSerial& serial, uint8_t slave_id, int8_t rx_pin, int8_t tx_pin, int8_t de_pin)
    : serial_(serial), slave_id_(slave_id), rx_pin_(rx_pin), tx_pin_(tx_pin), de_pin_(de_pin) {}

void SolisEnergySource::begin() {
    serial_.begin(9600, SERIAL_8N1, rx_pin_, tx_pin_);
    if (de_pin_ >= 0) {
        pinMode(de_pin_, OUTPUT);
        digitalWrite(de_pin_, LOW);
    }
    delay(100);
    poll();
}

void SolisEnergySource::loop() {
    uint32_t interval = (consecutive_failures_ >= 3) ? 15000 : 2000;
    if (millis() - last_poll_ < interval) return;
    last_poll_ = millis();
    poll();
}

void SolisEnergySource::poll() {
    data_.comms_ok = readRegisters();
    if (data_.comms_ok) {
        consecutive_failures_ = 0;
    } else {
        consecutive_failures_++;
    }
    computeMaxChargePower();
    cap_.has_max_charge_power = data_.comms_ok && data_.max_charge_power_w > 0;
}

bool SolisEnergySource::readRegisters() {
    bool ok = true;
    // PV Power: 33057–33058 (U32)
    data_.pv_power_w = readU32(33057);
    // Inverter AC Power: 33079–33080 (S32)
    data_.inverter_ac_power_w = readS32(33079);
    // Meter Export Power: 33130–33131 (S32)
    data_.meter_export_power_w = readS32(33130);
    // Battery SOC: 33139 (U16)
    data_.battery_soc_pct = readU16(33139);
    // Battery Power: 33149–33150 (S32)
    data_.battery_power_w = readS32(33149);
    // Battery Voltage: 33133 (U16, 0.1V)
    data_.battery_voltage_v = readFloatU16(33133, 0.1f);
    // Battery Charge Limit: 33143 (U16, 0.1A)
    data_.batt_charge_limit_a = readFloatU16(33143, 0.1f);
    // Battery Discharge Limit: 33144 (U16, 0.1A)
    data_.batt_discharge_limit_a = readFloatU16(33144, 0.1f);
    // Fallback: if any critical value is zero, comms failed
    if (data_.pv_power_w == 0 || data_.inverter_ac_power_w == 0) ok = false;
    return ok;
}

void SolisEnergySource::computeMaxChargePower() {
    if (data_.battery_voltage_v > 0 && data_.batt_charge_limit_a > 0) {
        data_.max_charge_power_w = data_.battery_voltage_v * data_.batt_charge_limit_a;
    } else {
        data_.max_charge_power_w = 0.0f;
    }
}


float SolisEnergySource::getPvPower() const {
    return data_.comms_ok ? data_.pv_power_w : 0;
}

float SolisEnergySource::getGridPower() const {
    return data_.comms_ok ? data_.meter_export_power_w : 0;
}

float SolisEnergySource::getBatterySOC() const {
    return data_.comms_ok ? data_.battery_soc_pct : 0;
}

float SolisEnergySource::getBatteryPower() const {
    if (!data_.comms_ok) return 0;
    // Returns raw value from inverter
    // User can configure invert_battery_sign if needed for their setup
    return data_.battery_power_w;
}

float SolisEnergySource::getMaxBatteryChargePowerW() const {
    return data_.comms_ok ? data_.max_charge_power_w : 0.0f;
}

const char* SolisEnergySource::getName() const {
    return "Solis Meter";
}

bool SolisEnergySource::hasError() const {
    return !data_.comms_ok;
}

bool SolisEnergySource::isOnline() {
    return data_.comms_ok;
}

void SolisEnergySource::setDe(bool tx) {
    if (de_pin_ >= 0) {
        digitalWrite(de_pin_, tx ? HIGH : LOW);
    }
}

uint16_t SolisEnergySource::calculateCrc(uint8_t* data, uint8_t len) {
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

uint32_t SolisEnergySource::readU32(uint16_t reg) {
    uint8_t request[8];
    request[0] = slave_id_;
    request[1] = 0x04;
    request[2] = (reg >> 8) & 0xFF;
    request[3] = reg & 0xFF;
    request[4] = 0x00;
    request[5] = 0x02;
    uint16_t crc = calculateCrc(request, 6);
    request[6] = crc & 0xFF;
    request[7] = (crc >> 8) & 0xFF;
    setDe(true);
    serial_.write(request, 8);
    serial_.flush();
    setDe(false);
    unsigned long start = millis();
    while (serial_.available() < 9) {
        if (millis() - start > 500) return 0;
        delay(1);
    }
    uint8_t response[9];
    for (int i = 0; i < 9; i++) response[i] = serial_.read();
    if (response[0] != slave_id_ || response[1] != 0x04 || response[2] != 4) return 0;
    uint16_t responseCrc = calculateCrc(response, 7);
    uint16_t receivedCrc = response[7] | (response[8] << 8);
    if (responseCrc != receivedCrc) return 0;
    uint32_t val = ((uint32_t)response[3] << 24) | ((uint32_t)response[4] << 16) | ((uint32_t)response[5] << 8) | (uint32_t)response[6];
    return val;
}

int32_t SolisEnergySource::readS32(uint16_t reg) {
    uint32_t uval = readU32(reg);
    return (int32_t)uval;
}

uint16_t SolisEnergySource::readU16(uint16_t reg) {
    uint8_t request[8];
    request[0] = slave_id_;
    request[1] = 0x04;
    request[2] = (reg >> 8) & 0xFF;
    request[3] = reg & 0xFF;
    request[4] = 0x00;
    request[5] = 0x01;
    uint16_t crc = calculateCrc(request, 6);
    request[6] = crc & 0xFF;
    request[7] = (crc >> 8) & 0xFF;
    setDe(true);
    serial_.write(request, 8);
    serial_.flush();
    setDe(false);
    unsigned long start = millis();
    while (serial_.available() < 7) {
        if (millis() - start > 500) return 0;
        delay(1);
    }
    uint8_t response[7];
    for (int i = 0; i < 7; i++) response[i] = serial_.read();
    if (response[0] != slave_id_ || response[1] != 0x04 || response[2] != 2) return 0;
    uint16_t responseCrc = calculateCrc(response, 5);
    uint16_t receivedCrc = response[5] | (response[6] << 8);
    if (responseCrc != receivedCrc) return 0;
    uint16_t val = ((uint16_t)response[3] << 8) | (uint16_t)response[4];
    return val;
}

float SolisEnergySource::readFloatU16(uint16_t reg, float scale) {
    uint16_t val = readU16(reg);
    return val * scale;
}
