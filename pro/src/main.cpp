/**
 * @file main.cpp
 * @brief SolarDiverter - Intelligent Solar Energy Diverter for ESP32
 * 
 * Controla uma carga resistiva baseada no excedente solar, com suporte a:
 * - Shelly EM (leitura de potência)
 * - Inversores solares (Modbus RTU)
 * - Shelly 3EM (3 fases)
 * - Web UI para configuração
 * - Display OLED
 * 
 * Pinout fixo:
 * - GPIO 25: PWM Output (carga)
 * - GPIO 2: OneWire (DS18B20)
 * - GPIO 4/15: I2C SDA/SCL (OLED)
 * - GPIO 0: Botão
 * - GPIO 32: LED Status
 * - GPIO 12/13/14/27: Relés
 */

#include <Arduino.h>
#include "core/system_core.h"

// Instância global do sistema
SystemCore system_core;

void setup() {
    system_core.begin();
}

void loop() {
    system_core.run();
}
