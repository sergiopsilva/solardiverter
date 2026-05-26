#pragma once
#include "models/energy_source.h"
#include <WiFiClient.h>

class SolisModbusTCP : public EnergySource {
public:
    SolisModbusTCP(const char* ip, uint16_t port = 502, uint8_t slave_id = 1);
    
    void begin() override;
    void loop() override;

    float getPvPower() const override { return data_.pv_power_w; }
    float getGridPower() const override { return data_.meter_export_power_w; }
    float getBatterySOC() const override { return data_.battery_soc_pct; }
    float getBatteryPower() const override { return data_.battery_power_w; }
    float getMaxBatteryChargePowerW() const override { return data_.max_charge_power_w; }
    
    const char* getName() const override { return "Solis (Modbus TCP)"; }
    bool hasError() const override { return has_error_; }
    bool isOnline() override { return !has_error_; }

    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power = true,
            .has_soc = true,
            .has_ess_power = true,
            .has_max_charge_power = true
        };
    }

private:
    struct SolisData {
        float pv_power_w = 0;
        float inverter_ac_power_w = 0;
        float meter_export_power_w = 0;
        float battery_soc_pct = 0;
        float battery_power_w = 0;
        float battery_voltage_v = 0;
        float batt_charge_limit_a = 0;
        float max_charge_power_w = 0;
    };

    void poll();
    bool readRegisters();
    void computeMaxChargePower();
    bool sendModbusRequest(uint16_t reg, uint16_t count);
    bool readModbusResponse(uint8_t* buffer, size_t expected_len);
    uint32_t parseU32(const uint8_t* data);
    int32_t parseS32(const uint8_t* data);
    uint16_t parseU16(const uint8_t* data);

    const char* ip_;
    uint16_t port_;
    uint8_t slave_id_;
    bool has_error_ = true;
    unsigned long last_poll_ = 0;
    uint8_t consecutive_failures_ = 0;
    
    WiFiClient client_;
    uint16_t transaction_id_ = 0;
    SolisData data_;
};
