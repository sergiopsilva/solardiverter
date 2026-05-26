#include "models/sources/modbus_universal_source.h"
#include <ArduinoJson.h>
#include <WiFi.h>

/**
 * @file modbus_universal_source.cpp
 * @brief Implementação do Modbus Universal Source para SolarDiverter Pro
 */

ModbusUniversalSource::ModbusUniversalSource()
    : modbus_client_(wifi_client_),
      connected_(false),
      has_error_(false),
      last_connect_attempt_(0),
      last_poll_ms_(0),
      grid_power_(0),
      pv_power_(0),
      battery_soc_(0),
      battery_power_(0),
      max_charge_power_(0),
      load_power_(0) {
    strcpy(name_buffer_, "Modbus Universal");
}

ModbusUniversalSource::~ModbusUniversalSource() {
    modbus_client_.stop();
}

void ModbusUniversalSource::begin() {
    Serial.println("[ModbusUniv] Initializing...");
    
    // Try to load config from SPIFFS
    if (!loadConfig()) {
        Serial.println("[ModbusUniv] No config found, using defaults");
    }
    
    modbus_client_.setTimeout(config_.timeout_ms);
    
    if (config_.enabled && strlen(config_.ip) > 0) {
        connectToDevice();
    }
    
    Serial.printf("[ModbusUniv] Configured: IP=%s Port=%d SlaveID=%d Registers=%d\n",
                  config_.ip, config_.porta, config_.slave_id, config_.num_registos);
}

void ModbusUniversalSource::loop() {
    if (!config_.enabled || config_.num_registos == 0) {
        return;
    }
    
    // Reconnect if needed (1s cooldown to avoid spamming when device is down)
    if (!connected_) {
        if (millis() - last_connect_attempt_ > 1000) {
            connectToDevice();
        }
        return;
    }
    
    // Poll registers
    if (millis() - last_poll_ms_ >= config_.poll_interval_ms) {
        pollRegisters();
        last_poll_ms_ = millis();
    }
}

bool ModbusUniversalSource::connectToDevice() {
    last_connect_attempt_ = millis();
    
    IPAddress ip;
    if (!ip.fromString(config_.ip)) {
        // Try DNS resolution
        Serial.printf("[ModbusUniv] Resolving hostname: %s\n", config_.ip);
        if (WiFi.hostByName(config_.ip, ip) != 1) {
            Serial.printf("[ModbusUniv] DNS resolution failed for: %s\n", config_.ip);
            has_error_ = true;
            return false;
        }
        Serial.printf("[ModbusUniv] Resolved to: %s\n", ip.toString().c_str());
    }
    
    Serial.printf("[ModbusUniv] Connecting to %s:%d...\n", config_.ip, config_.porta);
    
    if (!modbus_client_.begin(ip, config_.porta)) {
        Serial.println("[ModbusUniv] Connection failed");
        has_error_ = true;
        connected_ = false;
        return false;
    }
    
    Serial.println("[ModbusUniv] Connected!");
    connected_ = true;
    has_error_ = false;
    return true;
}

void ModbusUniversalSource::pollRegisters() {
    bool any_success = false;
    uint32_t now = millis();
    
    for (uint8_t i = 0; i < config_.num_registos; i++) {
        ModbusRegisterConfig& reg = config_.registos[i];
        
        if (!reg.ativo) continue;
        
        // Check if it's time to read this register
        if (now - reg.last_read_ms < reg.frequencia_ms) continue;
        
        float value = readRegister(reg);
        
        if (!reg.has_error) {
            reg.valor = value;
            reg.last_read_ms = now;
            any_success = true;
        }
    }
    
    if (any_success) {
        updateRoleCache();
        has_error_ = false;
    }
    
    // Check if still connected
    if (!modbus_client_.connected()) {
        connected_ = false;
        has_error_ = true;
    }
}

float ModbusUniversalSource::readRegister(ModbusRegisterConfig& reg) {
    uint8_t reg_count = getRegisterCount(reg.tipo_dado);
    uint16_t buffer[4] = {0};
    
    bool success = false;
    
    for (uint8_t retry = 0; retry < config_.retries && !success; retry++) {
        // Reconnect immediately if TCP was closed (e.g. SMA Sunny Boy closes after each transaction)
        if (!modbus_client_.connected()) {
            Serial.printf("[ModbusUniv] TCP closed, reconnecting (retry %d)...\n", retry);
            connected_ = false;
            if (!connectToDevice()) {
                reg.has_error = true;
                return 0;
            }
        }

        if (reg.tipo_registo == ModbusRegType::HOLDING) {
            success = modbus_client_.requestFrom(config_.slave_id, HOLDING_REGISTERS, reg.endereco, reg_count);
        } else {
            success = modbus_client_.requestFrom(config_.slave_id, INPUT_REGISTERS, reg.endereco, reg_count);
        }
        
        if (!success && retry < config_.retries - 1) {
            delay(50);
        }
    }
    
    if (!success) {
        reg.has_error = true;
        return 0;
    }
    
    // Read data
    for (uint8_t i = 0; i < reg_count && modbus_client_.available(); i++) {
        buffer[i] = modbus_client_.read();
    }
    
    reg.has_error = false;
    
    // Parse value with correct endianess
    float raw_value = parseValue(buffer, reg.tipo_dado, reg.endianess);
    
    // Apply scale and offset
    return (raw_value * reg.escala) + reg.offset;
}

float ModbusUniversalSource::parseValue(uint16_t* buffer, ModbusDataType type, ModbusEndian endian) {
    // Apply endian conversion
    uint8_t count = getRegisterCount(type);
    swapEndian(buffer, count, endian);
    
    switch (type) {
        case ModbusDataType::INT16: {
            // 0x8000 = SunSpec/SMA NaN for S16
            if (buffer[0] == 0x8000) return 0.0f;
            return (float)(int16_t)buffer[0];
        }
            
        case ModbusDataType::UINT16: {
            // 0xFFFF = SunSpec/SMA NaN for U16
            if (buffer[0] == 0xFFFF) return 0.0f;
            return (float)buffer[0];
        }
            
        case ModbusDataType::INT32: {
            int32_t val = ((int32_t)buffer[0] << 16) | buffer[1];
            // 0x80000000 = SunSpec/SMA NaN for S32
            if (val == (int32_t)0x80000000) return 0.0f;
            return (float)val;
        }
        
        case ModbusDataType::UINT32: {
            uint32_t val = ((uint32_t)buffer[0] << 16) | buffer[1];
            // 0xFFFFFFFF = SunSpec/SMA NaN for U32
            if (val == 0xFFFFFFFF) return 0.0f;
            return (float)val;
        }
        
        case ModbusDataType::FLOAT32: {
            uint32_t raw = ((uint32_t)buffer[0] << 16) | buffer[1];
            // 0x7FC00000 / 0xFFFFFFFF / 0x7FFFFFFF are common NaN sentinels
            if (raw == 0x7FC00000 || raw == 0xFFFFFFFF || raw == 0x7FFFFFFF) return 0.0f;
            float val;
            memcpy(&val, &raw, sizeof(float));
            // IEEE 754 NaN or Infinity check
            if (!isfinite(val)) return 0.0f;
            return val;
        }
        
        case ModbusDataType::INT64: {
            int64_t val = ((int64_t)buffer[0] << 48) | ((int64_t)buffer[1] << 32) |
                          ((int64_t)buffer[2] << 16) | buffer[3];
            return (float)val;
        }
        
        case ModbusDataType::UINT64: {
            uint64_t val = ((uint64_t)buffer[0] << 48) | ((uint64_t)buffer[1] << 32) |
                           ((uint64_t)buffer[2] << 16) | buffer[3];
            return (float)val;
        }
        
        case ModbusDataType::FLOAT64: {
            uint64_t raw = ((uint64_t)buffer[0] << 48) | ((uint64_t)buffer[1] << 32) |
                           ((uint64_t)buffer[2] << 16) | buffer[3];
            double val;
            memcpy(&val, &raw, sizeof(double));
            return (float)val;
        }
        
        default:
            return 0;
    }
}

void ModbusUniversalSource::swapEndian(uint16_t* buffer, uint8_t count, ModbusEndian endian) {
    switch (endian) {
        case ModbusEndian::AB:
            // Big-endian 16-bit - no swap needed (Modbus default)
            break;
            
        case ModbusEndian::BA:
            // Little-endian 16-bit - swap bytes in each word
            for (uint8_t i = 0; i < count; i++) {
                buffer[i] = (buffer[i] >> 8) | (buffer[i] << 8);
            }
            break;
            
        case ModbusEndian::ABCD:
            // Big-endian 32-bit - no swap needed
            break;
            
        case ModbusEndian::DCBA:
            // Little-endian 32-bit - reverse all bytes
            if (count >= 2) {
                uint16_t tmp = buffer[0];
                buffer[0] = (buffer[1] >> 8) | (buffer[1] << 8);
                buffer[1] = (tmp >> 8) | (tmp << 8);
            }
            break;
            
        case ModbusEndian::BADC:
            // Mid-big-endian - swap bytes in each word
            for (uint8_t i = 0; i < count; i++) {
                buffer[i] = (buffer[i] >> 8) | (buffer[i] << 8);
            }
            break;
            
        case ModbusEndian::CDAB:
            // Mid-little-endian - swap words
            if (count >= 2) {
                uint16_t tmp = buffer[0];
                buffer[0] = buffer[1];
                buffer[1] = tmp;
            }
            break;
    }
}

void ModbusUniversalSource::updateRoleCache() {
    // Reset cache
    grid_power_ = 0;
    pv_power_ = 0;
    battery_soc_ = 0;
    battery_power_ = 0;
    max_charge_power_ = 0;
    load_power_ = 0;
    
    // Update from registers
    for (uint8_t i = 0; i < config_.num_registos; i++) {
        ModbusRegisterConfig& reg = config_.registos[i];
        if (!reg.ativo || reg.has_error) continue;
        
        switch (reg.papel) {
            case ModbusRole::GRID_POWER:
                grid_power_ = reg.valor;
                break;
            case ModbusRole::PV_POWER:
                pv_power_ = reg.valor;
                break;
            case ModbusRole::BATTERY_SOC:
                battery_soc_ = reg.valor;
                break;
            case ModbusRole::BATTERY_POWER:
                battery_power_ = reg.valor;
                break;
            case ModbusRole::MAX_CHARGE_POWER:
                max_charge_power_ = reg.valor;
                break;
            case ModbusRole::LOAD_POWER:
                load_power_ = reg.valor;
                break;
            case ModbusRole::POTENCIA_PV1:
            case ModbusRole::POTENCIA_PV2:
                // Sum PV strings
                pv_power_ += reg.valor;
                break;
            default:
                break;
        }
    }
}

float ModbusUniversalSource::getValueByRole(ModbusRole role) const {
    for (uint8_t i = 0; i < config_.num_registos; i++) {
        const ModbusRegisterConfig& reg = config_.registos[i];
        if (reg.papel == role && reg.ativo && !reg.has_error) {
            return reg.valor;
        }
    }
    return 0;
}

// EnergySource interface implementations
float ModbusUniversalSource::getPvPower() const { return pv_power_; }
float ModbusUniversalSource::getGridPower() const { return grid_power_; }
float ModbusUniversalSource::getBatterySOC() const { return battery_soc_; }
float ModbusUniversalSource::getBatteryPower() const { return battery_power_; }
float ModbusUniversalSource::getMaxBatteryChargePowerW() const { return max_charge_power_; }

EnergySourceCapabilities ModbusUniversalSource::capabilities() const {
    // Check which roles are configured
    bool has_pv = false, has_soc = false, has_batt = false, has_max = false;
    
    for (uint8_t i = 0; i < config_.num_registos; i++) {
        const ModbusRegisterConfig& reg = config_.registos[i];
        if (!reg.ativo) continue;
        
        switch (reg.papel) {
            case ModbusRole::PV_POWER:
            case ModbusRole::POTENCIA_PV1:
            case ModbusRole::POTENCIA_PV2:
                has_pv = true;
                break;
            case ModbusRole::BATTERY_SOC:
                has_soc = true;
                break;
            case ModbusRole::BATTERY_POWER:
                has_batt = true;
                break;
            case ModbusRole::MAX_CHARGE_POWER:
                has_max = true;
                break;
            default:
                break;
        }
    }
    
    return {
        .has_export_power = true,
        .has_pv_power = has_pv,
        .has_soc = has_soc,
        .has_ess_power = has_batt,
        .has_max_charge_power = has_max
    };
}

const char* ModbusUniversalSource::getName() const { return name_buffer_; }
bool ModbusUniversalSource::hasError() const { return has_error_; }
bool ModbusUniversalSource::isOnline() { return connected_ && !has_error_; }

// JSON Configuration Methods
bool ModbusUniversalSource::loadConfig(const char* filename) {
    File file = SPIFFS.open(filename, "r");
    if (!file) {
        Serial.printf("[ModbusUniv] Config file not found: %s\n", filename);
        return false;
    }
    
    String json = file.readString();
    file.close();
    
    return importConfigFromJson(json.c_str());
}

bool ModbusUniversalSource::saveConfig(const char* filename) {
    String json = exportConfigToJson();
    
    File file = SPIFFS.open(filename, "w");
    if (!file) {
        Serial.printf("[ModbusUniv] Failed to save config: %s\n", filename);
        return false;
    }
    
    file.print(json);
    file.close();
    
    Serial.printf("[ModbusUniv] Config saved to %s\n", filename);
    return true;
}

bool ModbusUniversalSource::importConfigFromJson(const char* json) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, json);
    
    if (error) {
        Serial.printf("[ModbusUniv] JSON parse error: %s\n", error.c_str());
        return false;
    }
    
    // Parse modbus connection settings
    if (doc["modbus"].is<JsonObject>()) {
        JsonObject mb = doc["modbus"];
        strlcpy(config_.ip, mb["ip"] | "192.168.1.1", sizeof(config_.ip));
        config_.porta = mb["porta"] | 502;
        config_.slave_id = mb["slave_id"] | 1;
        config_.timeout_ms = mb["timeout_ms"] | 2000;
        config_.retries = mb["retries"] | 3;
        config_.poll_interval_ms = mb["poll_interval_ms"] | 2000;
        
        const char* tipo = mb["tipo_registo_default"] | "holding";
        config_.tipo_default = (strcmp(tipo, "input") == 0) ? ModbusRegType::INPUT_REG : ModbusRegType::HOLDING;
    }
    
    // Parse registers
    config_.num_registos = 0;
    if (doc["registos"].is<JsonArray>()) {
        JsonArray regs = doc["registos"];
        
        for (JsonObject reg : regs) {
            if (config_.num_registos >= MAX_MODBUS_REGISTERS) break;
            
            ModbusRegisterConfig& r = config_.registos[config_.num_registos];
            
            strlcpy(r.nome, reg["nome"] | "", sizeof(r.nome));
            r.endereco = reg["endereco"] | 0;
            r.escala = reg["escala"] | 1.0f;
            r.offset = reg["offset"] | 0.0f;
            r.frequencia_ms = reg["frequencia_ms"] | 2000;
            r.ativo = reg["ativo"] | true;
            
            // Type
            const char* tipo_reg = reg["tipo_registo"] | "holding";
            r.tipo_registo = (strcmp(tipo_reg, "input") == 0) ? ModbusRegType::INPUT_REG : ModbusRegType::HOLDING;
            
            // Data type
            r.tipo_dado = stringToDataType(reg["tipo_dado"] | "int16");
            
            // Endianess
            r.endianess = stringToEndian(reg["endianess"] | "ABCD");
            
            // Role
            r.papel = stringToModbusRole(reg["papel"] | "none");
            
            // Init runtime values
            r.valor = 0;
            r.last_read_ms = 0;
            r.has_error = false;
            
            config_.num_registos++;
        }
    }
    
    config_.enabled = (config_.num_registos > 0);
    
    Serial.printf("[ModbusUniv] Loaded %d registers from JSON\n", config_.num_registos);
    return true;
}

String ModbusUniversalSource::exportConfigToJson() const {
    JsonDocument doc;
    
    // Modbus connection
    JsonObject mb = doc["modbus"].to<JsonObject>();
    mb["ip"] = config_.ip;
    mb["porta"] = config_.porta;
    mb["slave_id"] = config_.slave_id;
    mb["timeout_ms"] = config_.timeout_ms;
    mb["retries"] = config_.retries;
    mb["poll_interval_ms"] = config_.poll_interval_ms;
    mb["tipo_registo_default"] = (config_.tipo_default == ModbusRegType::INPUT_REG) ? "input" : "holding";
    
    // Registers
    JsonArray regs = doc["registos"].to<JsonArray>();
    for (uint8_t i = 0; i < config_.num_registos; i++) {
        const ModbusRegisterConfig& r = config_.registos[i];
        JsonObject reg = regs.add<JsonObject>();
        
        reg["nome"] = r.nome;
        reg["endereco"] = r.endereco;
        reg["tipo_registo"] = (r.tipo_registo == ModbusRegType::INPUT_REG) ? "input" : "holding";
        
        // Data type string
        const char* tipo_dado[] = {"int16", "uint16", "int32", "uint32", "float32", "int64", "uint64", "float64"};
        reg["tipo_dado"] = tipo_dado[static_cast<int>(r.tipo_dado)];
        
        // Endianess string
        const char* endian[] = {"AB", "BA", "ABCD", "DCBA", "BADC", "CDAB"};
        reg["endianess"] = endian[static_cast<int>(r.endianess)];
        
        reg["escala"] = r.escala;
        reg["offset"] = r.offset;
        reg["frequencia_ms"] = r.frequencia_ms;
        reg["ativo"] = r.ativo;
        reg["papel"] = modbusRoleToString(r.papel);
    }
    
    String output;
    serializeJsonPretty(doc, output);
    return output;
}

String ModbusUniversalSource::getAllValuesJson() const {
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    
    for (uint8_t i = 0; i < config_.num_registos; i++) {
        const ModbusRegisterConfig& r = config_.registos[i];
        if (!r.ativo) continue;
        
        JsonObject reg = arr.add<JsonObject>();
        reg["nome"] = r.nome;
        reg["valor"] = r.valor;
        reg["papel"] = modbusRoleToString(r.papel);
        reg["erro"] = r.has_error;
    }
    
    String output;
    serializeJson(doc, output);
    return output;
}
