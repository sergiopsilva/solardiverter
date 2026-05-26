#ifndef HUAWEI_TCP_H
#define HUAWEI_TCP_H

#include "models/sources/modbus_tcp_generic.h"

// Huawei SUN2000 Modbus TCP wrapper
// Register map (validated from official Huawei documentation):
// - Grid Power: 37113 (S32, W) - Positive = import, Negative = export
// - PV Power: 32080 (U32, W)
// - Battery Power: 37765 (S32, W) - Positive = charging, Negative = discharging
// TESTING: Needs verification with real Huawei devices
class HuaweiModbusTCP : public ModbusTcpGenericSource {
public:
    HuaweiModbusTCP(const char* ip, uint16_t port, uint8_t slave_id)
        : ModbusTcpGenericSource(ip, port, slave_id, 
            37113,  // grid_reg
            32080,  // pv_reg
            1.0f,   // scale
            37765,  // battery_reg - Battery Power (S32)
            false)  // battery_invert - Huawei convention matches ours
    {}

    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power = true,
            .has_soc = false,
            .has_ess_power = true,
            .has_max_charge_power = false
        };
    }
    const char* getName() const override { return "Huawei SUN2000"; }
    bool isOnline() override { return !hasError(); }
};

#endif
