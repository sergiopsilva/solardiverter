# ☀️ SolarDiverter — FAQ / Perguntas Frequentes

## Funcionamento Básico

### P: Como funciona o controlo de carga?
**R:** O sistema calcula o excedente (Produção Solar - Consumo) e ajusta o PWM da carga:
- Se Excedente > 150W: aumenta PWM (até à potência máxima da carga)
- Se Excedente < 50W: reduz PWM para 0
- Zona entre 50-150W: mantém PWM anterior (histerese)

### P: Por que usar histerese?
**R:** Para evitar oscilações rápidas do PWM quando o excedente está perto do limiar. Sem histerese, o PWM poderia ligar/desligar a cada segundo.

### P: O sistema funciona sem WiFi?
**R:** Sim! O controlo de carga é totalmente local. WiFi/MQTT são opcionais para:
- Monitorização remota
- Integração domotizada
- Configuração Web UI

### P: Qual é a temperatura máxima de funcionamento?
**R:** O ESP32 aguenta até ~85°C. O sistema tem proteção a 60°C (reduz PWM em 50%).

---

## Sensores de Energia

### P: Qual é a diferença entre Shelly EM e 3EM?
**R:**
- **Shelly EM**: Monofásica (1 fase), melhor para casas pequenas
- **Shelly 3EM**: Trifásica (3 fases), para painéis/casarões maiores

### P: Posso usar múltiplos Shelly EM?
**R:** Atualmente não, mas pode ser adicionado. Para agora, use o IP do principal.

### P: Como integro um inversor Fronius/SMA?
**R:** Via Modbus RTU (RS485). Precisa:
1. Identificar endereço de registos da produção
2. Atualizar `inverter.cpp` com esses registos
3. Configurar slave ID e baud rate

### P: O sistema suporta baterias?
**R:** Não diretamente. Pode adaptar lendo o estado de carga via MQTT.

---

## Configuração

### P: Como mudo a senha WiFi depois?
**R:**
1. Botão pressionado → entra em Setup Mode
2. Conectar ao "SolarDiverter-Setup"
3. Aceder `http://192.168.4.1` e reconfigurar

### P: Posso usar um SSID com espaços/caracteres especiais?
**R:** Sim, o formulário suporta. Apenas evite ` " ' % ` que podem confundir o parsing.

### P: Qual é o tópico MQTT padrão?
**R:** `SolarDiverter/status` com JSON:
```json
{"solar":5000,"grid":-2000,"load":100}
```

### P: Posso desativar MQTT?
**R:** Sim, deixar unchecked "Enable MQTT" na Web UI.

---

## PWM e Carga

### P: Qual é a frequência PWM?
**R:** 10 Hz (default). Ajustável em `pinout.h`:
```cpp
constexpr uint32_t PWM_FREQUENCY = 10;  // Hz
```

### P: Qual é a potência máxima que posso controlar?
**R:** Depende do MOSFET/Triac:
- MOSFET típico: até 3-5 kW
- Triac: até 10+ kW
- Sempre verificar especificações

### P: O PWM é 0-100% ou 0-255?
**R:** Internamente 0-255 (8-bit), Web UI mostra 0-100%.

### P: Quanto tempo demora a rampa?
**R:** Por padrão 2 segundos. Ajustável em `load_control.cpp`:
```cpp
pwm_driver_->rampDuty(new_duty, 2000);  // 2s
```

---

## Display OLED

### P: Qual é o tamanho do display suportado?
**R:** 128x64 pixels SSD1306 (I2C padrão).

### P: Posso ligar um display maior?
**R:** Sim, com ajustes no código. O driver suporta SSD1306 até ~256x128.

### P: O display é obrigatório?
**R:** Não, é opcional. Sem display, o sistema funciona normalmente.

### P: Como adiciono mais informação ao display?
**R:** Editar `oled_display.cpp::drawStatus()`:
```cpp
void OLEDDisplay::drawStatus(...) {
    // Adicionar suas linhas aqui
    display_.drawString(0, 40, "Nova info aqui");
}
```

---

## Botão e LED

### P: O botão é obrigatório?
**R:** Não, é para rápido acesso a Setup Mode. Sem botão, rebootar com jumper.

### P: Qual é o debounce padrão?
**R:** 50ms, ajustável em `button_driver.cpp`:
```cpp
void ButtonDriver::update(uint32_t debounce_time_ms = 50)
```

### P: O LED é para quê?
**R:**
- Ligado fixo: Normal
- Piscar 500ms: Safe Mode (erro)
- Piscar 200ms: Setup Mode

### P: Posso usar RGB LED?
**R:** Sim, editar `led_driver.cpp` para usar 3 PWMs (R, G, B).

---

## Troubleshooting

### P: O ESP32 reinicia sozinho
**R:** Provável watchdog timeout. Verificar:
1. Loop muito lento (delay > 100ms)
2. Bloqueio em HTTP/WiFi
3. Stack overflow

### P: Sensores DS18B20 retornam -127°C
**R:** Sensor desconectado ou falha OneWire. Verificar:
- Ligação GPIO 2
- Pull-up 4.7kΩ
- Solda dos cabos

### P: MQTT nunca conecta
**R:** Verificar:
1. IP broker correto?
2. Porta correta (1883)?
3. Firewall abre a porta?
4. Credenciais (username/password)?

### P: Arquivo firmware.bin muito grande
**R:** Remover bibliotecas não usadas em `platformio.ini`:
```ini
lib_deps = 
    # Remover as que não usam
```

---

## Performance e Otimização

### P: Qual é o consumo de corrente?
**R:** Aproximadamente:
- Idle (WiFi off): ~80mA
- WiFi conectado: ~120-150mA
- Com MQTT: +20mA
- PWM 50%: +variável com carga

### P: Quanto "lag" há entre medição e ação?
**R:** Típico <200ms:
- 100ms loop
- 50-100ms Shelly poll
- 0ms PWM resposta

### P: Posso aumentar a frequência de loop?
**R:** Teoricamente sim, mas em troca de mais consumo. Atualmente 100ms é um bom trade-off.

### P: Qual é o tempo de reação para excedente?
**R:** Cerca de 5-10 segundos (polling + rampa).

---

## Expansões e Customizações

### P: Como adiciono um novo sensor?
**R:**
1. Criar novo driver em `src/drivers/novo_sensor.cpp`
2. Adicionar header em `include/drivers/novo_sensor.h`
3. Instanciar em `system_core.h`
4. Integrar em `system_core.cpp::updateSensors()`

### P: Como adiciono novo medidor de energia?
**R:** Similar ao Shelly EM:
1. Criar `shelly_novo.h/cpp` em `comms/`
2. Implementar método `poll()`
3. Integrar em `system_core.cpp`

### P: Posso usar FreeRTOS tasks?
**R:** Sim, usar:
```cpp
xTaskCreatePinnedToCore(task_func, "name", 4096, NULL, 1, NULL, 0);
```

### P: Como adiciono OTA Updates?
**R:** Usar `AsyncElegantOTA`:
```cpp
#include <AsyncElegantOTA.h>
AsyncElegantOTA.begin(&server);
```

---

## Configuração Avançada

### P: Qual é o endereço I2C do display?
**R:** Por padrão 0x3C. Verificar com:
```bash
python -m esptool read_flash ... (via pyfirmware scanner)
```

### P: Posso mudar os pinos?
**R:** **Não.** Os pinos estão fixos em `pinout.h` para estabilidade.

### P: Como ativo debug serial?
**R:** Abrir Serial Monitor em 115200 baud:
```bash
pio device monitor
```

### P: Posso aumentar o timeout do watchdog?
**R:** Sim, em `system_core.cpp`:
```cpp
watchdog_.init(20000);  // 20 segundos
```

---

## Compatibilidade

### P: Funciona em outros modelos ESP32?
**R:** Sim, mas pode precisar ajustar pinos. Padrão: ESP32-WROOM-32U.

### P: Qual é o ESP32 mínimo?
**R:** Qualquer com:
- 4 MB Flash
- 520 KB RAM
- 28+ GPIOs

### P: Posso usar ESP32-S3 ou ESP32-C3?
**R:** Sim, apenas atualizar `platformio.ini`:
```ini
board = esp32s3dev
```

---

## Segurança

### P: Quem pode aceder à Web UI?
**R:** Qualquer um na rede WiFi. Para proteger:
1. Adicionar autenticação HTTP (futuro)
2. Firewall da rede
3. Alterar porta padrão 80

### P: As credenciais WiFi são armazenadas seguras?
**R:** Atualmente em memória (RAM). Implementar EEPROM criptografada no futuro.

### P: Posso resetar as credenciais?
**R:** Sim, bootloop 3x rápido:
```cpp
// Conta resets, se > 2 em 10s, limpa config
```

---

## Suporte e Comunidade

### P: Onde encontro ajuda?
**R:** 
- [GitHub Issues](https://github.com/usuario/SolarDiverter/issues)
- Fórum de domotização português
- Discord de IoT em português

### P: Posso contribuir?
**R:** Sim! Pull requests bem-vindos. Verificar CONTRIBUTING.md

### P: Há exemplo de instalação completa?
**R:** Sim, verificar `ARCHITECTURE.md` e tutoriais em vídeo (YouTube futuro).

---

## Legislação

### P: É legal vender equipamento com SolarDiverter?
**R:** Depende:
- Deve cumprir normas de segurança (CE marking)
- Verificar regulações do país
- Consultar advogado se dúvida

### P: Que licença tem o código?
**R:** MIT License - use livremente em projetos.

---

**Última atualização:** Abril 2026
**Versão:** 1.0.3 (LITE) / 1.0.3 (PRO)

Dúvida não listada? Abrir issue no GitHub! 📧
