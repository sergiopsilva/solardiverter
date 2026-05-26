#ifndef SOLAREDGE_TCP_H
#define SOLAREDGE_TCP_H

#include "models/sources/modbus_tcp_generic.h"

// SolarEdge Modbus TCP wrapper
// NOTE: Uses common SunSpec/Modbus registers as a best-effort default.
// TESTING: SunSpec implementations vary; validate on real hardware.
class SolarEdgeModbusTCP : public ModbusTcpGenericSource {
public:
    // Suggested defaults from common mappings: Grid 40206, PV 40083
    SolarEdgeModbusTCP(const char* ip, uint16_t port, uint8_t slave_id)
        : ModbusTcpGenericSource(ip, port, slave_id, 40206, 40083, 1.0f) {}

    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power = true,
            .has_soc = false,
            .has_ess_power = false,
            .has_max_charge_power = false
        };
    }
    const char* getName() const override { return "SolarEdge (Generic/SunSpec)"; }
    bool isOnline() override { return !hasError(); }
};

#endif
