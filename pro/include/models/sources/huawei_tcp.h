#ifndef HUAWEI_TCP_H
#define HUAWEI_TCP_H

#include "models/sources/modbus_tcp_generic.h"

// Huawei SUN2000 Modbus TCP wrapper
// Register map (validated against FreeDS pablozg/freeds and official SUN2000 Modbus spec):
//   Grid Power  : 37113 (S32, W) — positive=import, negative=export
//   PV Power    : 32064 (S32, W) — "Total Input Power" (sum of all DC strings)
//   Battery SOC : 37004 (U16, %) — 0-100
//   Battery Pwr : 37001 (S32, W) — positive=charging, negative=discharging
//
// Previous version incorrectly used:
//   32080 for PV ("DC Power" — not available in all models)
//   37765 in the soc_reg slot (that's actually a battery power register)
class HuaweiModbusTCP : public ModbusTcpGenericSource {
public:
    HuaweiModbusTCP(const char* ip, uint16_t port, uint8_t slave_id)
        : ModbusTcpGenericSource(ip, port, slave_id,
            37113,   // grid_reg  — Grid exchange power (S32, W)
            32064,   // pv_reg    — Total Input Power (S32, W) [FreeDS validated]
            1.0f,    // scale
            37004,   // soc_reg   — Battery SOC (U16, %)
            37001,   // battery_reg — Battery Charge/Discharge Power (S32, W)
            false)   // battery_invert — Huawei: positive=charging matches our convention
    {}

    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power     = true,
            .has_soc          = true,
            .has_ess_power    = true,
            .has_max_charge_power = false
        };
    }
    const char* getName() const override { return "Huawei SUN2000"; }
    bool isOnline() override { return !hasError(); }
};

#endif
