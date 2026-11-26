#include "drivers/temperature_sensor.h"
#include "logger.h"

static const char* TAG = "TEMP";

TemperatureSensor::TemperatureSensor() 
    : one_wire_(PIN_ONEWIRE), sensors_(&one_wire_) {
    one_wire_pin_ = PIN_ONEWIRE;
}

void TemperatureSensor::setOneWirePin(uint8_t pin) {
    one_wire_pin_ = pin;
    pinMode(pin, INPUT_PULLUP);  // enable internal pull-up for OneWire bus
    one_wire_.begin(pin);
    sensors_.begin();
    sensors_.setWaitForConversion(false);
    device_count_ = sensors_.getDeviceCount();
    for (uint8_t i = 0; i < device_count_ && i < MAX_SENSORS; ++i) {
        sensors_.getAddress(device_addresses_[i], i);
        sensors_.setResolution(device_addresses_[i], 12);
        sensor_errors_[i] = false;
        error_count_[i] = 0;
    }
}

void TemperatureSensor::init() {
    pinMode(one_wire_pin_, INPUT_PULLUP);  // enable internal pull-up for OneWire bus
    one_wire_.begin(one_wire_pin_);
    sensors_.begin();
    sensors_.setWaitForConversion(false); // Async mode: requestTemperatures() returns immediately
    device_count_ = sensors_.getDeviceCount();
    
    LOGI(TAG, "OneWire scan: Found %d temperature sensor(s)", device_count_);
    
    // Procurar e armazenar endereços dos sensores
    for (uint8_t i = 0; i < device_count_ && i < MAX_SENSORS; ++i) {
        sensors_.getAddress(device_addresses_[i], i);
        // Configurar resolução para 12 bits
        sensors_.setResolution(device_addresses_[i], 12);
        
        // Log do endereço encontrado
        LOGI(TAG, "  Sensor %d: %s", i + 1, getAddressString(i).c_str());
    }
    
    if (device_count_ == 0) {
        LOGW(TAG, "WARNING: No temperature sensors found on OneWire bus!");
    }
}

void TemperatureSensor::rescan() {
    LOGI(TAG, "Re-scanning OneWire bus...");
    sensors_.begin();
    uint8_t new_count = sensors_.getDeviceCount();
    
    if (new_count != device_count_) {
        LOGI(TAG, "Sensor count changed: %d -> %d", device_count_, new_count);
        device_count_ = new_count;
        
        // Re-configure sensors
        for (uint8_t i = 0; i < device_count_ && i < MAX_SENSORS; ++i) {
            sensors_.getAddress(device_addresses_[i], i);
            sensors_.setResolution(device_addresses_[i], 12);
            LOGI(TAG, "  Sensor %d: %s", i + 1, getAddressString(i).c_str());
            // Reset error state for reconfigured sensors
            sensor_errors_[i] = false;
            error_count_[i] = 0;
        }
    }
}

void TemperatureSensor::startConversion() {
    sensors_.requestTemperatures();
    last_conversion_ms_ = millis();
}

bool TemperatureSensor::isConversionComplete() {
    // DS18B20 com 12 bits demora ~750ms
    return (millis() - last_conversion_ms_) >= 800;
}

void TemperatureSensor::readTemperatures() {
    for (uint8_t i = 0; i < device_count_ && i < MAX_SENSORS; i++) {
        float raw = sensors_.getTempC(device_addresses_[i]);
        // Filtrar valores de erro do DS18B20:
        // -127°C = erro de leitura/comunicação
        // 85°C = power-on default (leitura antes de conversão)
        if (raw == DEVICE_DISCONNECTED_C || raw == 85.0f) {
            // Incrementar contador de erro
            if (error_count_[i] < 255) error_count_[i]++;
            
            // Marcar erro se atingiu threshold
            if (error_count_[i] >= ERROR_THRESHOLD && !sensor_errors_[i]) {
                sensor_errors_[i] = true;
                LOGW(TAG, "Sensor %d (%s) marked as FAILED after %d errors", 
                     i + 1, getAddressString(i).c_str(), error_count_[i]);
            }
            // Manter último valor válido (não atualizar temps_[i])
            continue;
        }
        
        // Leitura válida - resetar contador e erro
        if (sensor_errors_[i]) {
            LOGI(TAG, "Sensor %d (%s) RECOVERED!", i + 1, getAddressString(i).c_str());
        }
        error_count_[i] = 0;
        sensor_errors_[i] = false;
        temps_[i] = raw;
    }
}

bool TemperatureSensor::hasSensorErrorByAddress(const char* addr_str) {
    if (strlen(addr_str) == 0) return false;
    for (uint8_t i = 0; i < device_count_ && i < MAX_SENSORS; i++) {
        if (getAddressString(i).equalsIgnoreCase(addr_str)) {
            return sensor_errors_[i];
        }
    }
    return false; // Address not found
}

String TemperatureSensor::getAddressString(uint8_t index) {
    if (index >= device_count_) return "";
    char addr[17];
    snprintf(addr, sizeof(addr), "%02x%02x%02x%02x%02x%02x%02x%02x", 
        device_addresses_[index][0], device_addresses_[index][1], device_addresses_[index][2], device_addresses_[index][3],
        device_addresses_[index][4], device_addresses_[index][5], device_addresses_[index][6], device_addresses_[index][7]
    );
    return String(addr);
}

float TemperatureSensor::getTempByAddress(const char* addr_str) {
    if (strlen(addr_str) == 0) return 0.0f;
    for (uint8_t i = 0; i < device_count_; i++) {
        if (getAddressString(i).equalsIgnoreCase(addr_str)) {
            return temps_[i];
        }
    }
    return 0.0f;
}
