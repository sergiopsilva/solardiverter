#ifndef SMA_TCP_H
#define SMA_TCP_H

#include "models/sources/modbus_tcp_generic.h"

// SMA Modbus TCP wrapper
// NOTE: Simple wrapper with commonly used SMA registers. Marked as TESTING.
class SMAModbusTCP : public ModbusTcpGenericSource {
public:
    // Example grid register (reported in some maps): 30865
    SMAModbusTCP(const char* ip, uint16_t port, uint8_t slave_id)
        : ModbusTcpGenericSource(ip, port, slave_id, 30865, 0, 1.0f) {}

    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power = false,
            .has_soc = false,
            .has_ess_power = false,
            .has_max_charge_power = false
        };
    }
    const char* getName() const override { return "SMA (Generic)"; }
    bool isOnline() override { return !hasError(); }
};

#endif
