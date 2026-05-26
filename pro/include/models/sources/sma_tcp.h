#ifndef SMA_TCP_H
#define SMA_TCP_H

#include "models/sources/modbus_tcp_generic.h"

// SMA Sunny Boy / Tripower Modbus TCP wrapper
// Register map (validated against FreeDS pablozg/freeds):
//   Grid Power (AC output) : 30865 (S32, W) — inverter AC output power
//   PV DC Input Power      : 30775 (S32, W) — total DC input from panels
// Note: For grid exchange (import/export), pair with an external meter
// (Shelly EM/3EM or SDM) as Sunny Boy has no grid meter built in.
class SMAModbusTCP : public ModbusTcpGenericSource {
public:
    SMAModbusTCP(const char* ip, uint16_t port, uint8_t slave_id)
        : ModbusTcpGenericSource(ip, port, slave_id,
            30865,   // grid_reg — Total AC output power (S32, W)
            30775,   // pv_reg   — Total DC input power (S32, W) [FreeDS validated]
            1.0f)    // scale
    {}

    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power     = true,
            .has_soc          = false,
            .has_ess_power    = false,
            .has_max_charge_power = false
        };
    }
    const char* getName() const override { return "SMA Sunny Boy/Tripower"; }
    bool isOnline() override { return !hasError(); }
};

#endif
