#ifndef SIGENERGY_MODBUS_TCP_H
#define SIGENERGY_MODBUS_TCP_H

#include <ArduinoModbus.h>
#include <WiFi.h>
#include "models/energy_source.h"

class SigenergyModbusTCP : public EnergySource {
private:
    const char* ip_;
    uint16_t port_;
    uint8_t slave_id_;
    bool has_error_ = false;

    float pv_power_ = 0.0f;
    float grid_power_ = 0.0f;
    float battery_soc_ = 0.0f;
    float battery_power_ = 0.0f;
    float max_charge_power_ = 0.0f;

public:
    SigenergyModbusTCP(const char* ip, uint16_t port = 502, uint8_t slave_id = 247);

    void begin() override;
    void loop() override;

    float getPvPower() const override { return pv_power_; }
    float getGridPower() const override { return grid_power_; }
    float getBatterySOC() const override { return battery_soc_; }
    float getBatteryPower() const override { return battery_power_; }
    float getMaxBatteryChargePowerW() const override { return max_charge_power_; }

    EnergySourceCapabilities capabilities() const override;
    const char* getName() const override { return "Sigenergy (Modbus TCP)"; }

    bool hasError() const override { return has_error_; }
    bool isOnline() override { return !has_error_; }
    uint32_t getLastUpdateMs() const override;

private:
    void poll();
    void parseRegisters(const uint16_t* block1, const uint16_t* block2);
    uint8_t consecutive_failures_ = 0;
};

#endif // SIGENERGY_MODBUS_TCP_H