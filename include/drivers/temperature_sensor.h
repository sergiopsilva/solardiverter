#ifndef TEMPERATURE_SENSOR_H
#define TEMPERATURE_SENSOR_H

#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "pinout.h"

/**
 * @file temperature_sensor.h
 * @brief Driver para sensores DS18B20 no barramento OneWire
 */

class TemperatureSensor {
public:
    TemperatureSensor();
    ~TemperatureSensor() = default;
    
    /**
     * Inicializa o barramento OneWire e procura dispositivos
     */
    void init();

    /**
     * Define o pino OneWire a usar para a sonda DS18B20
     */
    void setOneWirePin(uint8_t pin);
    
    /**
     * Inicia uma leitura assíncrona de temperatura
     */
    void startConversion();
    
    /**
     * Verifica se a conversão terminou
     */
    bool isConversionComplete();
    
    /**
     * Obtém a temperatura do sensor 1 (°C)
     */
    float getTemp1() const { return temps_[0]; }
    
    /**
     * Obtém a temperatura do sensor 2 (°C)
     */
    float getTemp2() const { return temps_[1]; }
    
    /**
     * Obtém a temperatura do sensor 3 (°C)
     */
    float getTemp3() const { return temps_[2]; }
    
    /**
     * Get temperature by device address string
     */
    float getTempByAddress(const char* addr_str);
    
    String getAddressString(uint8_t index);

    /**
     * Obtém o número de sensores encontrados
     */
    uint8_t getDeviceCount() const { return device_count_; }
    
    /**
     * Atualiza as leituras (chamar após isConversionComplete() == true)
     */
    void readTemperatures();
    
    /**
     * Verifica se um sensor tem erro de leitura (retorna true se erro)
     */
    bool hasSensorError(uint8_t index) const { return index < 3 ? sensor_errors_[index] : true; }
    
    /**
     * Verifica erro de sensor por endereço
     */
    bool hasSensorErrorByAddress(const char* addr_str);
    
    /**
     * Re-scan sensores no barramento
     */
    void rescan();
    
    /**
     * Obtém contador de erros consecutivos
     */
    uint8_t getErrorCount(uint8_t index) const { return index < 3 ? error_count_[index] : 0; }

private:
    OneWire one_wire_;
    DallasTemperature sensors_;
    DeviceAddress device_addresses_[3];
    uint8_t one_wire_pin_ = PIN_ONEWIRE;
    float temps_[3] = {0.0f, 0.0f, 0.0f};
    uint8_t device_count_ = 0;
    uint32_t last_conversion_ms_ = 0;
    bool sensor_errors_[3] = {false, false, false};
    uint8_t error_count_[3] = {0, 0, 0};
    static constexpr uint8_t ERROR_THRESHOLD = 5;  // Número de erros consecutivos para considerar falha
};

#endif // TEMPERATURE_SENSOR_H
