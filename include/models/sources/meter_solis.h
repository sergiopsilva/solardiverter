#pragma once
#include "models/energy_source.h"
#include <HardwareSerial.h>

struct SolisCapabilities {
    bool has_export_power = true;
    bool has_pv_power = true;
    bool has_soc = true;
    bool has_ess_power = true;
    bool has_max_charge_power = true;
};

struct SolisData {
    uint32_t pv_power_w = 0;
    int32_t inverter_ac_power_w = 0;
    int32_t meter_export_power_w = 0;
    uint16_t battery_soc_pct = 0;
    int32_t battery_power_w = 0;
    float battery_voltage_v = 0.0f;
    float batt_charge_limit_a = 0.0f;
    float batt_discharge_limit_a = 0.0f;
    float max_charge_power_w = 0.0f;
    bool comms_ok = false;
};

class SolisEnergySource : public EnergySource {
public:
    SolisEnergySource(HardwareSerial& serial, uint8_t slave_id = 1, int8_t rx_pin = 16, int8_t tx_pin = 17, int8_t de_pin = -1);
    void begin() override;
    void loop() override;

    float getPvPower() const override;
    float getGridPower() const override;
    float getBatterySOC() const override;
    float getBatteryPower() const override;
    const char* getName() const override;
    bool hasError() const override;
    bool isOnline() override;

    float getMaxBatteryChargePowerW() const override;

    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power = true,
            .has_soc = true,
            .has_ess_power = true,
            .has_max_charge_power = true
        };
    }

    const SolisData& getData() const { return data_; }

private:
    void poll();
    bool readRegisters();
    void computeMaxChargePower();
    void setDe(bool tx);
    uint16_t calculateCrc(uint8_t* data, uint8_t len);
    uint32_t readU32(uint16_t reg);
    int32_t readS32(uint16_t reg);
    uint16_t readU16(uint16_t reg);
    float readFloatU16(uint16_t reg, float scale);

    HardwareSerial& serial_;
    uint8_t slave_id_;
    int8_t rx_pin_;
    int8_t tx_pin_;
    int8_t de_pin_;
    unsigned long last_poll_ = 0;
    uint8_t consecutive_failures_ = 0;
    SolisCapabilities cap_;
    SolisData data_;
};
