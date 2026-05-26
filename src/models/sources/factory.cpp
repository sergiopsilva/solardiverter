#include "models/sources/source_factory.h"
#include "models/sources/sigenergy_modbus_tcp.h"
#include "config.h"

EnergySource* factoryFunction(int source_type, const EnergySourceConfig& config) {
    switch (source_type) {
        case SOURCE_SIGENERGY_TCP:
            return new SigenergyModbusTCP(config.ip, config.port, config.modbus_id);
    }
    return nullptr;
}