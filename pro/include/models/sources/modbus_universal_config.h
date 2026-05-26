#ifndef MODBUS_UNIVERSAL_CONFIG_H
#define MODBUS_UNIVERSAL_CONFIG_H

#include <Arduino.h>

/**
 * @file modbus_universal_config.h
 * @brief Configuração Modbus Universal para SolarDiverter Pro
 * 
 * Suporta qualquer dispositivo Modbus TCP com registos configuráveis
 */

#ifndef MAX_MODBUS_REGISTERS
#define MAX_MODBUS_REGISTERS 32
#endif

// Tipo de registo Modbus
enum class ModbusRegType : uint8_t {
    HOLDING = 0,   // Função 0x03 - Holding Registers
    INPUT_REG = 1  // Função 0x04 - Input Registers (renamed to avoid Arduino INPUT macro conflict)
};

// Tipo de dado do registo
enum class ModbusDataType : uint8_t {
    INT16 = 0,      // Inteiro 16-bit com sinal
    UINT16 = 1,     // Inteiro 16-bit sem sinal
    INT32 = 2,      // Inteiro 32-bit com sinal
    UINT32 = 3,     // Inteiro 32-bit sem sinal
    FLOAT32 = 4,    // Ponto flutuante 32-bit IEEE 754
    INT64 = 5,      // Inteiro 64-bit com sinal
    UINT64 = 6,     // Inteiro 64-bit sem sinal
    FLOAT64 = 7     // Ponto flutuante 64-bit
};

// Endianess (ordem dos bytes)
enum class ModbusEndian : uint8_t {
    AB = 0,         // Big-endian 16-bit (padrão Modbus)
    BA = 1,         // Little-endian 16-bit
    ABCD = 2,       // Big-endian 32-bit (padrão)
    DCBA = 3,       // Little-endian 32-bit
    BADC = 4,       // Mid-big-endian (word swap)
    CDAB = 5        // Mid-little-endian (byte swap)
};

// Papéis internos suportados
enum class ModbusRole : uint8_t {
    NONE = 0,
    GRID_POWER = 1,
    PV_POWER = 2,
    LOAD_POWER = 3,
    BATTERY_SOC = 4,
    BATTERY_POWER = 5,
    BATTERY_CHARGE_CURRENT = 6,
    BATTERY_DISCHARGE_CURRENT = 7,
    BATTERY_VOLTAGE = 8,
    INVERTER_STATE = 9,
    ALARM_CODE = 10,
    TEMPERATURA_INVERSOR = 11,
    TEMPERATURA_BATERIA = 12,
    ENERGIA_TOTAL_KWH = 13,
    ENERGIA_DIA_KWH = 14,
    FREQUENCIA_REDE = 15,
    TENSAO_REDE = 16,
    CORRENTE_REDE = 17,
    TENSAO_PV1 = 18,
    CORRENTE_PV1 = 19,
    POTENCIA_PV1 = 20,
    TENSAO_PV2 = 21,
    CORRENTE_PV2 = 22,
    POTENCIA_PV2 = 23,
    MAX_CHARGE_POWER = 24,
    MAX_DISCHARGE_POWER = 25,
    CUSTOM_1 = 26,
    CUSTOM_2 = 27,
    CUSTOM_3 = 28,
    CUSTOM_4 = 29
};

// Estrutura de um registo configurável
struct ModbusRegisterConfig {
    char nome[24];                  // Nome descritivo
    uint16_t endereco;              // Endereço Modbus
    ModbusRegType tipo_registo;     // holding ou input
    ModbusDataType tipo_dado;       // Tipo de dado
    ModbusEndian endianess;         // Ordem dos bytes
    float escala;                   // Multiplicador
    float offset;                   // Offset a adicionar
    uint32_t frequencia_ms;         // Intervalo de leitura
    ModbusRole papel;               // Papel interno
    bool ativo;                     // Ativo ou não
    
    // Valor lido (runtime)
    float valor;
    uint32_t last_read_ms;
    bool has_error;
};

// Estrutura principal de configuração Modbus Universal
struct ModbusUniversalConfig {
    // Conexão
    char ip[16];
    uint16_t porta;
    uint8_t slave_id;
    uint16_t timeout_ms;
    uint8_t retries;
    ModbusRegType tipo_default;
    uint32_t poll_interval_ms;
    
    // Registos
    ModbusRegisterConfig registos[MAX_MODBUS_REGISTERS];
    uint8_t num_registos;
    
    // Flag de ativo
    bool enabled;
    
    // Construtor com defaults
    ModbusUniversalConfig() {
        memset(ip, 0, sizeof(ip));
        strcpy(ip, "192.168.1.1");
        porta = 502;
        slave_id = 1;
        timeout_ms = 2000;
        retries = 3;
        tipo_default = ModbusRegType::HOLDING;
        poll_interval_ms = 2000;
        num_registos = 0;
        enabled = false;
        
        // Inicializar registos
        for (int i = 0; i < MAX_MODBUS_REGISTERS; i++) {
            memset(&registos[i], 0, sizeof(ModbusRegisterConfig));
            registos[i].escala = 1.0f;
            registos[i].frequencia_ms = 2000;
            registos[i].papel = ModbusRole::NONE;
        }
    }
};

// Funções auxiliares para conversão de strings
inline const char* modbusRoleToString(ModbusRole role) {
    switch (role) {
        case ModbusRole::GRID_POWER: return "grid_power";
        case ModbusRole::PV_POWER: return "pv_power";
        case ModbusRole::LOAD_POWER: return "load_power";
        case ModbusRole::BATTERY_SOC: return "battery_soc";
        case ModbusRole::BATTERY_POWER: return "battery_power";
        case ModbusRole::BATTERY_CHARGE_CURRENT: return "battery_charge_current";
        case ModbusRole::BATTERY_DISCHARGE_CURRENT: return "battery_discharge_current";
        case ModbusRole::BATTERY_VOLTAGE: return "battery_voltage";
        case ModbusRole::INVERTER_STATE: return "inverter_state";
        case ModbusRole::ALARM_CODE: return "alarm_code";
        case ModbusRole::TEMPERATURA_INVERSOR: return "temperatura_inversor";
        case ModbusRole::TEMPERATURA_BATERIA: return "temperatura_bateria";
        case ModbusRole::ENERGIA_TOTAL_KWH: return "energia_total_kwh";
        case ModbusRole::ENERGIA_DIA_KWH: return "energia_dia_kwh";
        case ModbusRole::FREQUENCIA_REDE: return "frequencia_rede";
        case ModbusRole::TENSAO_REDE: return "tensao_rede";
        case ModbusRole::CORRENTE_REDE: return "corrente_rede";
        case ModbusRole::MAX_CHARGE_POWER: return "max_charge_power";
        case ModbusRole::MAX_DISCHARGE_POWER: return "max_discharge_power";
        default: return "none";
    }
}

inline ModbusRole stringToModbusRole(const char* str) {
    if (!str) return ModbusRole::NONE;
    if (strcmp(str, "grid_power") == 0) return ModbusRole::GRID_POWER;
    if (strcmp(str, "pv_power") == 0) return ModbusRole::PV_POWER;
    if (strcmp(str, "load_power") == 0) return ModbusRole::LOAD_POWER;
    if (strcmp(str, "battery_soc") == 0) return ModbusRole::BATTERY_SOC;
    if (strcmp(str, "battery_power") == 0) return ModbusRole::BATTERY_POWER;
    if (strcmp(str, "battery_charge_current") == 0) return ModbusRole::BATTERY_CHARGE_CURRENT;
    if (strcmp(str, "battery_discharge_current") == 0) return ModbusRole::BATTERY_DISCHARGE_CURRENT;
    if (strcmp(str, "battery_voltage") == 0) return ModbusRole::BATTERY_VOLTAGE;
    if (strcmp(str, "inverter_state") == 0) return ModbusRole::INVERTER_STATE;
    if (strcmp(str, "alarm_code") == 0) return ModbusRole::ALARM_CODE;
    if (strcmp(str, "temperatura_inversor") == 0) return ModbusRole::TEMPERATURA_INVERSOR;
    if (strcmp(str, "temperatura_bateria") == 0) return ModbusRole::TEMPERATURA_BATERIA;
    if (strcmp(str, "energia_total_kwh") == 0) return ModbusRole::ENERGIA_TOTAL_KWH;
    if (strcmp(str, "energia_dia_kwh") == 0) return ModbusRole::ENERGIA_DIA_KWH;
    if (strcmp(str, "frequencia_rede") == 0) return ModbusRole::FREQUENCIA_REDE;
    if (strcmp(str, "tensao_rede") == 0) return ModbusRole::TENSAO_REDE;
    if (strcmp(str, "corrente_rede") == 0) return ModbusRole::CORRENTE_REDE;
    if (strcmp(str, "max_charge_power") == 0) return ModbusRole::MAX_CHARGE_POWER;
    if (strcmp(str, "max_discharge_power") == 0) return ModbusRole::MAX_DISCHARGE_POWER;
    return ModbusRole::NONE;
}

inline ModbusDataType stringToDataType(const char* str) {
    if (!str) return ModbusDataType::INT16;
    if (strcmp(str, "int16") == 0) return ModbusDataType::INT16;
    if (strcmp(str, "uint16") == 0) return ModbusDataType::UINT16;
    if (strcmp(str, "int32") == 0) return ModbusDataType::INT32;
    if (strcmp(str, "uint32") == 0) return ModbusDataType::UINT32;
    if (strcmp(str, "float32") == 0) return ModbusDataType::FLOAT32;
    if (strcmp(str, "int64") == 0) return ModbusDataType::INT64;
    if (strcmp(str, "uint64") == 0) return ModbusDataType::UINT64;
    if (strcmp(str, "float64") == 0) return ModbusDataType::FLOAT64;
    return ModbusDataType::INT16;
}

inline ModbusEndian stringToEndian(const char* str) {
    if (!str) return ModbusEndian::ABCD;
    if (strcmp(str, "AB") == 0) return ModbusEndian::AB;
    if (strcmp(str, "BA") == 0) return ModbusEndian::BA;
    if (strcmp(str, "ABCD") == 0) return ModbusEndian::ABCD;
    if (strcmp(str, "DCBA") == 0) return ModbusEndian::DCBA;
    if (strcmp(str, "BADC") == 0) return ModbusEndian::BADC;
    if (strcmp(str, "CDAB") == 0) return ModbusEndian::CDAB;
    return ModbusEndian::ABCD;
}

inline uint8_t getRegisterCount(ModbusDataType type) {
    switch (type) {
        case ModbusDataType::INT16:
        case ModbusDataType::UINT16:
            return 1;
        case ModbusDataType::INT32:
        case ModbusDataType::UINT32:
        case ModbusDataType::FLOAT32:
            return 2;
        case ModbusDataType::INT64:
        case ModbusDataType::UINT64:
        case ModbusDataType::FLOAT64:
            return 4;
        default:
            return 1;
    }
}

#endif // MODBUS_UNIVERSAL_CONFIG_H
