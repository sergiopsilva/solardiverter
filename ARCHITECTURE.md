# ☀️ SolarDiverter — Arquitetura do Sistema

## Visão Geral

SolarDiverter é um desviador inteligente de energia solar modular baseado em ESP32, projetado para desviar o excedente de energia solar para uma carga resistiva.

```
┌─────────────────────────────────────────────────────────────┐
│                     SOLARDIVERTER                           │
│                    ESP32-WROOM-32U                          │
└─────────────────────────────────────────────────────────────┘
       │                    │                    │
       ├──────────────┬─────┴─────────────┬──────┤
       │              │                   │      │
    Drivers         Comms              Tasks    Core
    ──────         ─────               ─────    ────
    • PWM          • WiFi              • Load   • System
    • Sensors      • MQTT              • Control • Watchdog
    • LED          • HTTP              • Sense  • Mode
    • Buttons      • Shelly EM                   Mgmt
    • Relés        • Shelly 3EM
    • Display      • Modbus
    • OneWire      • OTA (future)
```

## Módulos

### Core (core/)
Núcleo central do sistema:
- **system_core.h/cpp**: Orquestração de todos os componentes
- **watchdog.h/cpp**: Monitor de segurança com reset automático

### Drivers (drivers/)
Abstrações de hardware:
- **pwm_driver**: Controlo PWM com rampa suave
- **temperature_sensor**: Leitura de DS18B20 via OneWire
- **led_driver**: LED de status com blink/heartbeat
- **button_driver**: Botão com debounce
- **relay_driver**: Saídas digitais para relés

### Comunicações (comms/)
Conectividade e protocolos:
- **wifi_manager**: Gestão WiFi STA/AP
- **mqtt_manager**: Cliente MQTT com auto-reconexão
- **http_server**: Web server para UI e API REST
- **shelly_em**: Leitor HTTP para Shelly EM
- **shelly_3em**: Leitor HTTP para Shelly 3EM
- **inverter**: Cliente Modbus RTU para inversores

### UI (ui/)
Interface de utilizador:
- **oled_display**: Display OLED SSD1306 via I2C
  - Splash screen na inicialização
  - Tela de status com power/WiFi
  - Tela de erro/aviso

### Tasks (tasks/)
Tarefas de aplicação:
- **load_control**: Algoritmo de controlo de carga
  - Cálculo de excedente
  - Ajuste PWM com histerese
  - Proteção térmica

## Fluxo de Dados

```
┌─────────────────────────────────────────────────────────────┐
│ Sensores de Energia (Shelly EM, 3EM, Inversor)            │
│ ↓                                                           │
│ UpdatePower() - Agrega dados de múltiplas fontes          │
│ ↓                                                           │
│ LoadControl::Update() - Calcula excedente e ajusta PWM    │
│ ↓                                                           │
│ PWM Driver - Aplica ao hardware                           │
│ ↓                                                           │
│ System State - Atualiza estado global                      │
│ ↓                                                           │
│ Display/MQTT/HTTP - Apresenta informação                   │
└─────────────────────────────────────────────────────────────┘
```

## Máquina de Estados

```
    ┌──────────────┐
    │  SAFE_MODE   │ ← Erro/Inicialização
    │ (LED pisca)  │
    └──────┬───────┘
           │ (Config OK)
           ↓
    ┌──────────────┐
    │   NORMAL     │ ← Funcionamento normal
    │ (LED fixo)   │
    └──────┬───────┘
           ↑ (Botão pressionado)
           │ ↓
    ┌──────────────┐
    │    SETUP     │ ← Reconfiguração WiFi
    │ (LED rápido) │
    └──────────────┘
```

## Estrutura de Configuração

```
SystemConfig
├── WiFiConfig
│   ├── ssid
│   ├── password
│   └── timeout_ms
├── MQTTConfig
│   ├── broker
│   ├── port
│   ├── username/password
│   └── enabled
├── ShellyEMConfig
│   ├── ip
│   ├── port
│   └── enabled
├── Shelly3EMConfig
├── InversorConfig
│   ├── slave_id
│   ├── baud_rate
│   └── enabled
└── PWMConfig
    ├── min_duty
    ├── max_duty
    └── ramp_time_ms
```

## Estado Global (SystemState)

```
SystemState
├── mode: OperationMode
├── wifi_connected: bool
├── mqtt_connected: bool
├── pwm_duty: uint8_t (0-255)
├── SensorData
│   ├── temp_1, temp_2, temp_3
│   └── last_update_ms
├── PowerData
│   ├── solar_production_w
│   ├── grid_power_w
│   ├── excess_power_w
│   ├── load_power_w
│   └── last_update_ms
├── uptime_ms
└── last_heartbeat_ms
```

## Loop Principal

```cpp
void SystemCore::run() {
    watchdog_.feed();
    
    if (elapsed >= 100ms) {
        handleButtonInput();
        updateSensors();      // Ler DS18B20
        updatePower();        // Polling Shelly/Modbus
        updateDisplay();      // OLED
        updateMQTT();         // Publish
    }
    
    http_server_.handleClient();
    led_driver_.update();     // Blink/heartbeat
    pwm_driver_.update();     // Rampa
}
```

## Algoritmo de Controlo de Carga

```
Excess = SolarProduction - GridPower

Se Excess > (Threshold + Hysteresis):
    DesiredDuty = (Excess / 1000) * 255
Senão se Excess < (Threshold - Hysteresis):
    DesiredDuty = 0
Senão:
    DesiredDuty = CurrentDuty (manter)

Se Temp > 60°C:
    DesiredDuty = DesiredDuty * 0.5 (proteção térmica)

Ramp(CurrentDuty -> DesiredDuty, 2s)
```

### Histerese

A histerese evita oscilação rápida do PWM quando o excedente está perto do limiar:
- Ligar: Excess > 150W (100 + 50)
- Desligar: Excess < 50W (100 - 50)
- Zona intermédia: mantém estado anterior

## Integração MQTT

```
Publicados (qos=0, retain=false):
├── SolarDiverter/status       → JSON completo
├── SolarDiverter/solar_power  → W
├── SolarDiverter/grid_power   → W
├── SolarDiverter/load_pwm     → %
├── SolarDiverter/temp/1       → °C
├── SolarDiverter/temp/2       → °C
└── SolarDiverter/temp/3       → °C

Subscritos:
├── SolarDiverter/cmd/pwm      → 0-255 (controlo manual)
├── SolarDiverter/cmd/mode     → 0/1/2 (mudança modo)
└── SolarDiverter/cmd/restart  → 1 (restart)
```

## Pinout Fixo

| GPIO | Função | Tipo | Notas |
|------|--------|------|-------|
| 0 | Botão | INPUT_PULLUP | Debounce 50ms |
| 2 | LED Status | OUTPUT | PWM/Blink |
| 12 | Relé 1 | OUTPUT | Active HIGH |
| 13 | Relé 2 | OUTPUT | Active HIGH |
| 14 | Relé 3 | OUTPUT | Active HIGH |
| 16 | Modbus RX | INPUT | UART1 |
| 17 | Modbus TX | OUTPUT | UART1 |
| 21 | OLED SDA | I2C | Pull-up 4.7k |
| 22 | OLED SCL | I2C | Pull-up 4.7k |
| 25 | PWM Output | OUTPUT | 5kHz, 8-bit |
| 27 | Relé 4 | OUTPUT | Active HIGH |
| 32 | OneWire | I/O | Pull-up 4.7k |

## Expansões Futuras

- [ ] Modbus TCP (em vez de RTU apenas)
- [ ] Modo multi-zona (várias cargas independentes)
- [ ] Previsão de produção (Weather API)
- [ ] Armazenamento de histórico em SD/SPIFFS
- [ ] Controlo via Home Assistant
- [ ] OTA Updates automáticos
- [ ] Proteção contra sobrecarga (PID)
- [ ] Modo noturno (economia)

## Performance

- **Loop**: 100ms (ciclo de controlo)
- **PWM**: 5kHz
- **OneWire**: Conversão assíncrona (~750ms)
- **HTTP**: Polling na mudança (não bloqueante)
- **Watchdog**: 10s timeout

## Segurança

- Watchdog reset em caso de hang
- Histerese para evitar oscilação
- Proteção térmica automática
- Validação de entrada em formulários
- Sem credentials armazenadas em plain-text (EEPROM futuro)
