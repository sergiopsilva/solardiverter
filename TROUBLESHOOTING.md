# ☀️ SolarDiverter — Guia de Troubleshooting

## Problemas Comuns

### 1. Display OLED não funciona

**Sintomas:**
- Display em branco ou sem imagem
- Sem crash do ESP32

**Verificações:**
```
1. Verificar ligações I2C (GPIO 21=SDA, GPIO 22=SCL)
2. Testar com multímetro: 3.3V em SDA/SCL
3. Verificar pull-ups de 4.7kΩ
4. Verificar endereço I2C: 0x3C (padrão SSD1306)
```

**Correção:**
```cpp
// Diagnóstico no Serial:
void diag_i2c() {
    Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
    for (int i = 0; i < 128; i++) {
        Wire.beginTransmission(i);
        if (Wire.endTransmission() == 0) {
            Serial.printf("Found I2C device at 0x%02X\n", i);
        }
    }
}
```

---

### 2. WiFi não conecta

**Sintomas:**
- WiFi Status: "Offline"
- Não consegue aceder Web UI

**Verificações:**
1. SSID e password corretos?
2. Modo AP ativo? (LED a piscar rápido)
3. WiFi router visível?
4. Distância e sinal forte?

**Troubleshooting:**
```cpp
// Ativar debug serial
// No setup():
Serial.printf("Connecting to: %s\n", config_.wifi.ssid);
Serial.printf("WiFi Status: %d\n", WiFi.status());
// WL_CONNECT_FAILED = 4
// WL_CONNECTION_LOST = 5
// WL_CONNECTED = 3
```

**Forçar modo AP:**
```cpp
// Pressionar botão ao ligar para ativar Setup Mode
// Depois conectar a "SolarDiverter-Setup" (sem password)
```

---

### 3. Sensores DS18B20 não leem

**Sintomas:**
- Temperatura = 0°C ou DEVICE_DISCONNECTED (-127°C)
- Erros OneWire

**Verificações:**
```
1. GPIO 32 ligado corretamente
2. Pull-up 4.7kΩ entre GPIO 32 e 3.3V
3. Sensores com endereços únicos?
4. Ligações soldadas corretamente?
```

**Diagnóstico:**
```cpp
void diag_onewire() {
    Serial.println("OneWire devices found:");
    temp_sensor_.init();
    int count = temp_sensor_.getDeviceCount();
    Serial.printf("Total: %d\n", count);
    
    for (int i = 0; i < count; i++) {
        Serial.printf("Device %d: ", i);
        // Address aqui...
    }
}
```

**Reset OneWire:**
1. Desligar sensores
2. Desligar pull-up
3. Ligar novamente

---

### 4. Relés não funcionam

**Sintomas:**
- Relés não ligam/desligam
- Sem som/clique

**Verificações:**
```
GPIOs: 12, 13, 14, 27
Tensão: 3.3V quando HIGH, 0V quando LOW
Corrente: ~10mA por GPIO
```

**Teste manual:**
```cpp
void test_relays() {
    relay_driver_.init();
    
    for (int i = 0; i < 4; i++) {
        relay_driver_.on((RelayDriver::RelayIndex)i);
        delay(1000);
        relay_driver_.off((RelayDriver::RelayIndex)i);
        delay(1000);
    }
}
```

---

### 5. Leitura de Shelly EM falha

**Sintomas:**
- Solar Power = 0W
- Grid Power não atualiza

**Verificações:**
1. Shelly EM acessível? `ping 192.168.1.50`
2. Web browser consegue aceder? `http://192.168.1.50/emeter/0?get_status`
3. Resposta JSON válida?

**Debug:**
```cpp
// Forçar manual poll no loop():
if (shelly_em_.poll()) {
    Serial.printf("Solar: %.0fW\n", shelly_em_.getPowerExported());
} else {
    Serial.println("Shelly EM poll failed");
}
```

---

### 6. Modbus não comunica com inversor

**Sintomas:**
- Solar Power sempre 0W
- Sem resposta Modbus

**Verificações:**
```
UART1: TX=GPIO17, RX=GPIO16
Baud rate correto? (padrão 9600)
Slave ID correto? (padrão 1)
RS485/RTU converter ligado?
```

**Teste com Serial Debugger:**
```cpp
// Enviar comando Modbus bruto via Serial1
Serial1.print("01 03 00 0C 00 02 84 0A\r\n");  // Ler 0x0C-0x0D, slave 1
```

---

### 7. LED de status não funciona

**Sintomas:**
- LED sempre apagado
- Não pisca em Safe Mode

**Verificações:**
```
GPIO 2 acesso livre?
Tensão: 3.3V quando HIGH
Corrente: <50mA LED
```

**Teste:**
```cpp
void test_led() {
    led_driver_.init();
    
    led_driver_.on();
    delay(1000);
    
    led_driver_.off();
    delay(1000);
    
    led_driver_.blink(500);  // Piscar 500ms
}
```

---

### 8. Botão não responde

**Sintomas:**
- Pressão não é detectada
- Não consegue entrar em Setup Mode

**Verificações:**
```
GPIO 0 é INPUT_PULLUP (HIGH = não pressionado)
Debounce: 50ms padrão
Pull-up: 10kΩ interno (OK)
```

**Teste:**
```cpp
void test_button() {
    button_driver_.init();
    
    while (true) {
        button_driver_.update();
        if (button_driver_.wasPressed()) {
            Serial.println("Button pressed!");
        }
        delay(10);
    }
}
```

---

### 9. PWM não controla carga

**Sintomas:**
- Carga sempre ligada/desligada
- PWM % não muda

**Verificações:**
```
GPIO 25 gerando PWM? (5kHz)
Voltímetro: 0-3.3V (ripple AC ~1kHz)
Duty cicle: 0-255 (8-bit)
```

**Teste:**
```cpp
void test_pwm() {
    pwm_driver_.init();
    
    for (int duty = 0; duty <= 255; duty += 10) {
        pwm_driver_.setDuty(duty);
        Serial.printf("PWM: %d\n", duty);
        delay(500);
    }
    
    // Testar rampa
    pwm_driver_.rampDuty(255, 5000);  // 5s rampa
}
```

---

### 10. Crash/Reset aleatório

**Sintomas:**
- Watchdog reset frequente
- Mensagem "Task watchdog woken up"

**Causas comuns:**
1. Bloqueio no loop principal (delay longo)
2. Alocação dinâmica excessiva
3. Stack overflow
4. WiFi/HTTP hang

**Solução:**
```cpp
// No loop(), garantir que:
watchdog_.feed();  // SEMPRE no início

// Evitar delay > 100ms
// Usar non-blocking calls
```

---

### 11. Memória insuficiente (OOM)

**Sintomas:**
- Falha alocação JSON
- Comportamento errático

**Verificação:**
```cpp
void diag_memory() {
    Serial.printf("Free heap: %d bytes\n", ESP.getFreeHeap());
    Serial.printf("Min free heap: %d bytes\n", ESP.getMinFreeHeap());
    Serial.printf("Max alloc: %d bytes\n", ESP.getMaxAllocHeap());
}
```

**Otimizações:**
- Usar StaticJsonDocument em vez de DynamicJsonDocument
- Ler strings de PROGMEM (FLASH)
- Reduzir buffers

---

## Serial Debug

### Enable Debug Output

```cpp
// No setup():
Serial.begin(115200);
Serial.println("\n\nSolarDiverter Debug");

// Ao longo do código:
Serial.printf("Solar: %.0fW\n", solar);
Serial.printf("Grid: %.0fW\n", grid);
Serial.printf("PWM: %d%%\n", pwm);
```

### Monitor Serial

**Windows:**
```cmd
platformio device monitor -p COM3 -b 115200
```

**Linux/macOS:**
```bash
platformio device monitor -p /dev/ttyUSB0 -b 115200
```

---

## Ferramentas de Diagnóstico

### esptool.py

```bash
# Informação do chip
python -m esptool read_mac

# Ler partições
python -m esptool read_flash_status

# Reset
python -m esptool write_flash 0x00 0x00
```

### Web Browser Tools

1. Aceder a `http://<IP>`
2. Abrir DevTools (F12)
3. Console: verificar erros JavaScript
4. Network: ver requisições HTTP

---

## Checklist de Setup

- [ ] Compilação OK (sem warnings graves)
- [ ] Upload OK
- [ ] Serial output visível
- [ ] LED Status pisca (inicialização)
- [ ] Display OLED mostra splash
- [ ] WiFi conecta (ou AP ativo)
- [ ] Web UI acessível
- [ ] Sensores leem valores
- [ ] PWM controla carga
- [ ] Botão responde
- [ ] Relés comutam

---

## Contacto e Suporte

Se os problemas persistirem:
1. Verificar logs seriais completos
2. Tirar fotos das ligações
3. Fornecer platformio.ini e circuito
4. Testar em hardware diferente se possível
