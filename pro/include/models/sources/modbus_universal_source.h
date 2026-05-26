#ifndef MODBUS_UNIVERSAL_SOURCE_H
#define MODBUS_UNIVERSAL_SOURCE_H

#include "models/energy_source.h"
#include "models/sources/modbus_universal_config.h"
#include <WiFiClient.h>
#include <ArduinoModbus.h>
#include <ArduinoJson.h>
#include <SPIFFS.h>

/**
 * @file modbus_universal_source.h
 * @brief Fonte de energia Modbus Universal para SolarDiverter Pro
 * 
 * Suporta qualquer dispositivo Modbus TCP com configuração JSON dinâmica
 */

class ModbusUniversalSource : public EnergySource {
public:
    ModbusUniversalSource();
    ~ModbusUniversalSource();
    
    // EnergySource interface
    void begin() override;
    void loop() override;
    
    float getPvPower() const override;
    float getGridPower() const override;
    float getBatterySOC() const override;
    float getBatteryPower() const override;
    float getMaxBatteryChargePowerW() const override;
    
    EnergySourceCapabilities capabilities() const override;
    const char* getName() const override;
    bool hasError() const override;
    bool isOnline() override;
    
    // Pro-specific methods
    bool loadConfig(const char* filename = "/modbus_universal.json");
    bool saveConfig(const char* filename = "/modbus_universal.json");
    bool importConfigFromJson(const char* json);
    String exportConfigToJson() const;
    
    // Getters for UI
    ModbusUniversalConfig& getConfig() { return config_; }
    const ModbusUniversalConfig& getConfig() const { return config_; }
    
    // Get value by role
    float getValueByRole(ModbusRole role) const;
    
    // Get all register values for display
    String getAllValuesJson() const;
    
private:
    ModbusUniversalConfig config_;
    WiFiClient wifi_client_;
    ModbusTCPClient modbus_client_;
    
    bool connected_;
    bool has_error_;
    uint32_t last_connect_attempt_;
    uint32_t last_poll_ms_;
    
    char name_buffer_[32];
    
    // Cached role values for quick access
    float grid_power_;
    float pv_power_;
    float battery_soc_;
    float battery_power_;
    float max_charge_power_;
    float load_power_;
    
    // Internal methods
    bool connectToDevice();
    void pollRegisters();
    float readRegister(ModbusRegisterConfig& reg);
    float parseValue(uint16_t* buffer, ModbusDataType type, ModbusEndian endian);
    void updateRoleCache();
    
    // Byte order conversion
    void swapEndian(uint16_t* buffer, uint8_t count, ModbusEndian endian);
};

#endif // MODBUS_UNIVERSAL_SOURCE_H
