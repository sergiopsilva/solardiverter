#ifndef SIMULATED_SOURCE_H
#define SIMULATED_SOURCE_H

#include "models/energy_source.h"

class SimulatedSource : public EnergySource {
public:
    void begin() override { Serial.println("[Source] Simulated initialized"); }
    void loop() override {
        // Gera dados fictícios oscilantes
        float angle = millis() / 5000.0;
        float battery_angle = millis() / 20000.0; // Ciclo mais lento para bateria
        
        grid_power_ = 2000 * sin(angle); // -2000W a +2000W
        pv_power_ = 3000 * max(0.0f, (float)cos(angle)); // 0 a 3000W
        
        // Simular bateria oscilando entre 70-90% SOC (centro ~80%)
        battery_soc_ = 80.0f + 10.0f * sin(battery_angle);
        
        // Simular carga/descarga: positivo = carga, negativo = descarga
        // Usar um ciclo diferente para parecer mais realista
        float charge_angle = millis() / 8000.0;
        battery_power_ = 1500 * sin(charge_angle); // -1500W a +1500W
    }

    float getPvPower() const override { return pv_power_; }
    float getGridPower() const override { return grid_power_; }
    float getBatterySOC() const override { return battery_soc_; }
    float getBatteryPower() const override { return battery_power_; }
    float getMaxBatteryChargePowerW() const override { return 3000.0f; }
    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power = true,
            .has_soc = true,
            .has_ess_power = true,
            .has_max_charge_power = true
        };
    }
    const char* getName() const override { return "Simulated"; }
    bool hasError() const override { return false; }
    bool isOnline() override { return true; }

private:
    float pv_power_ = 0;
    float grid_power_ = 0;
    float battery_soc_ = 80.0f;
    float battery_power_ = 0;
};

#endif
