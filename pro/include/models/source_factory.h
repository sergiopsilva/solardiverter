#include "models/sources/meter_solis.h"
#include "models/sources/solis_modbus_tcp.h"
#ifndef SOURCE_FACTORY_H
#define SOURCE_FACTORY_H

#include "models/energy_source.h"
#include "config.h"

// Includes de todas as implementações
#include "models/sources/simulated_source.h"
#include "models/sources/shelly_http_source.h"
#include "models/sources/shelly_pro_http_source.h"
#include "models/sources/shelly_gen3_http_source.h"
#include "models/sources/shelly_3em_http_source.h"
#include "models/sources/foxess_modbus_tcp.h"
#include "models/sources/growatt_modbus_tcp.h"
#include "models/sources/solax_modbus_rtu.h"
#include "models/sources/solax_modbus_tcp.h"
#include "models/sources/fronius_http_source.h"
#include "models/sources/onofre_sse_source.h"
#include "models/sources/goodwe_modbus_tcp.h"
#include "models/sources/freeds_http_source.h"
#include "models/sources/solax_http_source.h"
#include "models/sources/modbus_tcp_generic.h"
#include "models/sources/mqtt_energy_source.h"
#include "models/sources/sdm_modbus_rtu.h"
// Newly added wrappers (basic/testing)
#include "models/sources/huawei_tcp.h"
#include "models/sources/solaredge_tcp.h"
#include "models/sources/sma_tcp.h"
#include "models/sources/sma_webconnect_http_source.h"
#include "models/sources/freepocket_http_source.h"
#include "models/sources/enphase_envoy_http_source.h"
#include "models/sources/easyhan_http_source.h"
#include "models/sources/sigenergy_modbus_tcp.h"
#include "models/sources/marstek_venus_modbus.h"

#ifdef FIRMWARE_PRO
#include "models/sources/modbus_universal_source.h"
#endif

#define SOURCE_SIGENERGY_TCP 100 // Unique identifier for Sigenergy Modbus TCP

class SourceFactory {
public:
    static EnergySource* createSource(const String& type, const EnergySourceConfig& cfg) {
        // Explicitly disabled / no source
        if (type == "none" || type.isEmpty()) return nullptr;

        // Solis (Ginlong) - RTU e TCP
        if (type == "meter_solis" || type == "solis_rtu") {
            static HardwareSerial solisSerial(2); // UART2 padrão
            return new SolisEnergySource(solisSerial, cfg.modbus_id, cfg.rx_pin, cfg.tx_pin, cfg.de_pin);
        }
        if (type == "solis_tcp") {
            return new SolisModbusTCP(cfg.ip, cfg.port, cfg.modbus_id);
        }
        if (type == "simulated") return new SimulatedSource();
        
        // Shelly meters (Gen1, Gen2, Gen3, 3EM)
        if (type == "shelly_http") return new ShellyHttpSource(cfg.ip);
        if (type == "shelly_em_gen3") return new ShellyGen3HttpSource(cfg.ip);
        
        // Shelly Pro 3EM (Gen2/Gen3) com suporte a fases - requer config extra de shelly_pro_3em
        // Nota: Quando usada como source, as opções de fase vêm da config global
        if (type == "shelly_pro_http" || type == "shelly_pro_3em") {
            // Este source recebe configuração extra via g_config.shelly_pro_3em
            extern SystemConfig g_config;
            return new ShellyProHttpSource(
                cfg.ip,
                g_config.shelly_pro_3em.phase_mode,
                g_config.shelly_pro_3em.diverter_phase,
                g_config.shelly_pro_3em.diverter_phase_max_w,
                g_config.shelly_pro_3em.phase_protection_enabled
            );
        }
        // Shelly Pro 3EM como fonte de PV: soma das 3 fases = produção solar (micro-inversores, etc.)
        if (type == "shelly_pro_3em_pv") {
            return new ShellyProHttpSource(
                cfg.ip,
                PhaseCalcMode::TOTAL,   // sempre soma as 3 fases
                1, 9999.0f, false,      // sem proteção de fase
                true                    // pv_mode = true
            );
        }
        
        // Shelly 3EM com suporte a fases - requer config extra de shelly_3em
        // Nota: Quando usada como source, as opções de fase vêm da config global
        if (type == "shelly_3em") {
            // Este source recebe configuração extra via g_config.shelly_3em
            extern SystemConfig g_config;
            return new Shelly3EMHttpSource(
                cfg.ip,
                g_config.shelly_3em.phase_mode,
                g_config.shelly_3em.diverter_phase,
                g_config.shelly_3em.diverter_phase_max_w,
                g_config.shelly_3em.phase_protection_enabled
            );
        }
        // Shelly 3EM como fonte de PV: soma das 3 fases = produção solar (micro-inversores, etc.)
        if (type == "shelly_3em_pv") {
            return new Shelly3EMHttpSource(
                cfg.ip,
                PhaseCalcMode::TOTAL,   // sempre soma as 3 fases
                1, 9999.0f, false,      // sem proteção de fase
                true                    // pv_mode = true
            );
        }
        
        // Generic Modbus (aceita ambas as variantes de nome)
        if (type == "modbus_generic" || type == "modbus_tcp_generic") {
            return new ModbusTcpGenericSource(
                cfg.ip, cfg.port, cfg.modbus_id, 
                cfg.grid_reg, cfg.pv_reg, cfg.scale_factor,
                cfg.soc_reg, cfg.batt_power_reg, 
                cfg.invert_battery_sign, cfg.use_input_registers,
                cfg.use_32bit_registers, cfg.swap_words, cfg.soc_scale_10,
                cfg.phase_count,
                cfg.grid_reg_l2, cfg.grid_reg_l3,
                cfg.load_reg, cfg.load_reg_l2, cfg.load_reg_l3
            );
        }
        
        #ifdef FIRMWARE_PRO
        // Modbus Universal - Configuração dinâmica via JSON (somente versão PRO)
        if (type == "modbus_universal") {
            ModbusUniversalSource* src = new ModbusUniversalSource();
            src->loadConfig(); // Carrega config de /modbus_universal.json
            return src;
        }
        #endif
        
        // Presets: dedicated wrappers (basic/testing) using generic Modbus mapping
        if (type == "huawei_tcp") return new HuaweiModbusTCP(cfg.ip, cfg.port, cfg.modbus_id);
        if (type == "solaredge_tcp") return new SolarEdgeModbusTCP(cfg.ip, cfg.port, cfg.modbus_id);
        if (type == "sma_tcp") return new SMAModbusTCP(cfg.ip, cfg.port, cfg.modbus_id);
        if (type == "sma_webconnect_http") return new SMAWebConnectHttpSource(cfg.ip, cfg.port > 0 ? cfg.port : 80, cfg.username, cfg.password);

        // Inverters - Modbus TCP
        if (type == "foxess_tcp") return new FoxEssModbusTCP(cfg.ip, cfg.port, cfg.modbus_id);
        if (type == "growatt_tcp") return new GrowattModbusTCP(cfg.ip, cfg.port, cfg.modbus_id);
        if (type == "solax_tcp") return new SolaxModbusTCP(cfg.ip, cfg.port, cfg.modbus_id);
        if (type == "goodwe_tcp") return new GoodWeModbusTCP(cfg.ip, cfg.port, cfg.modbus_id);
        
        // Sigenergy - Modbus TCP (default slave ID 247)
        if (type == "sigenergy_tcp") return new SigenergyModbusTCP(cfg.ip, cfg.port, cfg.modbus_id > 0 ? cfg.modbus_id : 247);
        
        // Inverters - Modbus RTU
        if (type == "solax_rtu") return new SolaxModbusRTU(cfg.modbus_id);
        
        // Energy Meters - Modbus RTU (SDM120, DDS238, etc.)
        // Note: SDM RTU requires HardwareSerial setup, create with defaults
        // For custom pins, user should configure via advanced settings
        if (type == "sdm_rtu") {
            static HardwareSerial sdmSerial(2); // Use UART2
            return new SdmModbusRtuSource(sdmSerial, cfg.modbus_id, cfg.rx_pin, cfg.tx_pin, cfg.de_pin);
        }
        
        // Inverters - HTTP
        if (type == "fronius_http") return new FroniusHttpSource(cfg.ip);
        if (type == "freeds_http") return new FreedsHttpSource(cfg.ip);
        if (type == "freepocket_http") return new FreePocketHttpSource(cfg.ip, cfg.username, cfg.password);
        if (type == "solax_http") return new SolaxHttpSource(cfg.ip, cfg.username, cfg.password);
        if (type == "onofre_sse") return new OnofreSSESource(cfg.ip);
        if (type == "easyhan_http") return new EasyHanHttpSource(cfg.ip);
        
        // Enphase Envoy (pre-V7 with password, V7+ with token)
        if (type == "enphase_http") return new EnphaseEnvoyHttpSource(cfg.ip, cfg.password, 1, false);
        if (type == "enphase_v7_http") return new EnphaseEnvoyHttpSource(cfg.ip, cfg.password, 1, true);
        
        // MQTT Source
        if (type == "mqtt_source") {
            return new MqttEnergySource(
                cfg.mqtt_broker, cfg.mqtt_port,
                cfg.mqtt_topic_grid, cfg.mqtt_topic_solar,
                cfg.mqtt_topic_battery, cfg.mqtt_topic_soc,
                cfg.mqtt_user, cfg.mqtt_pass
            );
        }

        // AC-coupled batteries — Modbus TCP
        // marstek_venus_v3: native Ethernet (SOC reg 32104, Power reg 32102)
        if (type == "marstek_venus_v3") {
            uint16_t soc_r   = cfg.soc_reg  > 0 ? cfg.soc_reg   : 32104;
            uint16_t pwr_r   = cfg.batt_power_reg > 0 ? cfg.batt_power_reg : 32102;
            return new MarstekVenusModbusTCP(cfg.ip, cfg.port > 0 ? cfg.port : 502,
                                             cfg.modbus_id > 0 ? cfg.modbus_id : 1,
                                             soc_r, pwr_r, true);
        }
        // marstek_venus_v2: via Elfin-EW11 bridge (SOC reg 34002, Power reg 30001)
        if (type == "marstek_venus_v2") {
            uint16_t soc_r   = cfg.soc_reg  > 0 ? cfg.soc_reg   : 34002;
            uint16_t pwr_r   = cfg.batt_power_reg > 0 ? cfg.batt_power_reg : 30001;
            return new MarstekVenusModbusTCP(cfg.ip, cfg.port > 0 ? cfg.port : 502,
                                             cfg.modbus_id > 0 ? cfg.modbus_id : 1,
                                             soc_r, pwr_r, true);
        }
        
        return nullptr;
    }
};

#endif
