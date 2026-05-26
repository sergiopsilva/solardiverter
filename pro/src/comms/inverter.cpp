#include "comms/inverter.h"
#include "logger.h"

#define TAG "INV"

Inverter::Inverter() {
}

void Inverter::init(const InversorConfig& config) {
    config_ = config;
    
    // Configurar UART para Modbus (Serial1: GPIO 17=TX, 16=RX)
    Serial1.begin(config_.baud_rate, SERIAL_8N1, PIN_MODBUS_RX, PIN_MODBUS_TX);
    
    // Configurar Modbus
    mb_.begin(config_.slave_id, Serial1);
    last_poll_ms_ = millis();
    LOGI(TAG, "Initialized modbus at %d baud, Slave ID: %d", config_.baud_rate, config_.slave_id);
}

bool Inverter::poll() {
    if (!config_.enabled) {
        return false;
    }
    
    uint32_t now = millis();
    uint32_t effective_interval = (consecutive_errors_ >= 3) ? 15000 : config_.poll_interval_ms;
    if ((now - last_poll_ms_) < effective_interval) {
        return false;
    }
    
    last_poll_ms_ = now;
    
    // Node ID já definido no begin(), mas garantimos se necessário mudar dinamicamente
    // No ModbusMaster v2, o ID do slave é passado no begin ou em cada chamada
    
    // Limpar buffer RX antes de começar nova transação (evita dados stale)
    while (Serial1.available()) {
        Serial1.read();
    }
    
    // Ler 1 registo (16-bit) ou 2 (32-bit)
    uint8_t result = mb_.readHoldingRegisters(0x0001, 1);
    
    if (result == mb_.ku8MBSuccess) {
        // Exemplo: Potência direta em W
        solar_production_w_ = static_cast<float>(mb_.getResponseBuffer(0));
        connected_ = true;
        consecutive_errors_ = 0;
        LOGD(TAG, "Solar Power: %.1f W", solar_production_w_);
        return true;
    } else {
        LOGE(TAG, "Read failure: 0x%02X", result);
        connected_ = false;
        consecutive_errors_++;
        
        // Após 3 erros consecutivos, fazer reset completo da porta serial
        if (consecutive_errors_ >= 3) {
            LOGW(TAG, "Multiple failures, resetting serial port...");
            Serial1.end();
            delay(50);
            Serial1.begin(config_.baud_rate, SERIAL_8N1, PIN_MODBUS_RX, PIN_MODBUS_TX);
            // Limpar qualquer lixo após reinicialização
            while (Serial1.available()) {
                Serial1.read();
            }
            // Manter consecutive_errors_ >= 3 para backoff continuar
        }
        return false;
    }
}
