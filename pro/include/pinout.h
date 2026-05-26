#ifndef PINOUT_H
#define PINOUT_H

/**
 * @file pinout.h
 * @brief Definição fixa de pinos para SolarDiverter ESP32-WROOM-32U
 * 
 * Todos os pinos estão definidos como constantes globais (constexpr).
 * NÃO MODIFICAR - Pinout fixo obrigatório.
 */

// PWM Outputs para controlo de cargas resistivas (4 canais)
constexpr uint8_t PIN_PWM_OUTPUT = 25;    // Canal 0 (compatibilidade legacy)
constexpr uint8_t PIN_PWM_1 = 25;         // Canal 0
constexpr uint8_t PIN_PWM_2 = 26;         // Canal 1
constexpr uint8_t PIN_PWM_3 = 33;         // Canal 2
constexpr uint8_t PIN_PWM_4 = 5;          // Canal 3

// Array de pinos PWM para acesso indexado
constexpr uint8_t PIN_PWM[4] = {PIN_PWM_1, PIN_PWM_2, PIN_PWM_3, PIN_PWM_4};

// DS18B20 - OneWire BUS partilhado (3 sensores)
constexpr uint8_t PIN_ONEWIRE = 2;

// OLED Display I2C
constexpr uint8_t PIN_OLED_SDA = 4;
constexpr uint8_t PIN_OLED_SCL = 15;
constexpr uint8_t PIN_OLED_RST = 16;  // Reset for integrated OLED boards (Heltec/WiFi Kit)

// Botão físico (INPUT_PULLUP)
constexpr uint8_t PIN_BUTTON = 0;

// LED de status (SAFE MODE, heartbeat)
constexpr uint8_t PIN_LED_STATUS = 32;

// Saídas digitais para relés
constexpr uint8_t PIN_RELAY_1 = 12;
constexpr uint8_t PIN_RELAY_2 = 13;
constexpr uint8_t PIN_RELAY_3 = 14;
constexpr uint8_t PIN_RELAY_4 = 27;

// Comunicação RS485 / Modbus (Serial1)
constexpr uint8_t PIN_MODBUS_TX = 17;
constexpr uint8_t PIN_MODBUS_RX = 16;

// PWM Configuration - 4 canais independentes com timers separados
constexpr uint8_t PWM_NUM_CHANNELS = 4;
constexpr uint8_t PWM_CHANNEL = 0;        // Canal legacy para compatibilidade
constexpr uint8_t PWM_CHANNELS[4] = {0, 1, 2, 3};  // Canais LEDC
constexpr uint8_t PWM_TIMERS[4] = {0, 1, 2, 3};    // Timers LEDC (frequência independente)
constexpr uint32_t PWM_FREQUENCY = 10;    // 10 Hz default
constexpr uint8_t PWM_RESOLUTION = 8;     // 8-bit (0-255)

#endif // PINOUT_H
