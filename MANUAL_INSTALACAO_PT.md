# ☀️ SolarDiverter — Manual de Instalação e Configuração

**Versão:** 1.0.3  
**Data:** Março 2026

---

## Índice

1. [Introdução](#1-introdução)
2. [Requisitos de Hardware](#2-requisitos-de-hardware)
3. [Instalação do Firmware](#3-instalação-do-firmware)
4. [Configuração Inicial](#4-configuração-inicial)
5. [Fontes de Dados de Energia](#5-fontes-de-dados-de-energia)
6. [Modos de Operação](#6-modos-de-operação)
7. [Configuração de Sensores de Temperatura](#7-configuração-de-sensores-de-temperatura)
8. [Agendamentos (Schedules)](#8-agendamentos-schedules)
9. [Cenários de Utilização](#9-cenários-de-utilização)
10. [Configurações Avançadas](#10-configurações-avançadas)
11. [Resolução de Problemas](#11-resolução-de-problemas)

---

## 1. Introdução

O **SolarDiverter** é um sistema baseado em ESP32 para desvio de excedente solar para cargas resistivas (ex: termoacumuladores). O firmware monitoriza a energia da rede em tempo real e ajusta a potência PWM da carga para maximizar o autoconsumo solar.

### Características Principais

- ✅ **4 canais PWM** independentes para múltiplas cargas
- ✅ **4 sensores DS18B20** para monitorização térmica
- ✅ **4 agendamentos** programáveis com controlo de temperatura
- ✅ **4 relés** de saída para automação
- ✅ **Peak Shaving** - Limitação de importação da rede
- ✅ **Proteção térmica** automática do TRIAC
- ✅ **Interface Web** responsiva em 5 idiomas
- ✅ **Display OLED** para visualização local
- ✅ **MQTT** para integração domótica
- ✅ **Suporte a 20+ inversores/medidores** de energia

---

## 2. Requisitos de Hardware

### 2.1 Placa ESP32

| Componente | Especificação |
|------------|---------------|
| Microcontrolador | ESP32-WROOM-32 / 32U |
| Flash | Mínimo 4MB |
| RAM | 320KB (interno) |

### 2.2 Pinout Fixo

| Função | GPIO | Descrição |
|--------|------|-----------|
| **PWM Canal 0** | 25 | Saída PWM principal |
| **PWM Canal 1** | 26 | Saída PWM secundária |
| **PWM Canal 2** | 33 | Saída PWM terciária |
| **PWM Canal 3** | 5 | Saída PWM quaternária |
| **OneWire** | 2 | Bus DS18B20 (até 4 sensores) |
| **OLED SDA** | 4 | Display I2C |
| **OLED SCL** | 15 | Display I2C |
| **OLED RST** | 16 | Reset display (Heltec) |
| **Botão** | 0 | Botão físico (INPUT_PULLUP) |
| **LED Status** | 32 | LED indicador |
| **Relé 1** | 12 | Saída digital |
| **Relé 2** | 13 | Saída digital |
| **Relé 3** | 14 | Saída digital |
| **Relé 4** | 27 | Saída digital |
| **Modbus TX** | 17 | RS485 transmissão |
| **Modbus RX** | 16 | RS485 receção |

### 2.3 Componentes Opcionais

- **Display OLED** 0.96" ou 1.3" I2C SSD1306
- **Sensores DS18B20** (até 4, encapsulados à prova de água)
- **Módulo RS485** MAX485/MAX3485 para Modbus RTU
- **Módulo TRIAC/SSR** para controlo de potência
- **Fonte alimentação** 5V/1A

---

## 3. Instalação do Firmware

### 3.1 Método 1: Scripts de Flash (Recomendado)

**Windows — LITE:**
```batch
cd espflash_lite
flash.bat COM4
```

**Windows — PRO:**
```batch
cd espflash_pro
flash.bat COM4
```

Substitua `COM4` pela porta correta (ver Gestor de Dispositivos).

### 3.2 Método 2: PlatformIO

```bash
# Compilar e fazer upload
pio run --target upload

# Upload do filesystem (Web UI)
pio run --target uploadfs

# Upload de ambos
pio run --target upload --target uploadfs
```

### 3.4 Ficheiros de Firmware

| Ficheiro | Descrição |
|----------|-----------|
| `firmware_lite.bin` | Firmware versão LITE (em `espflash_lite/`) |
| `firmware_pro.bin` | Firmware versão PRO (em `espflash_pro/`) |
| `bootloader.bin` | Bootloader ESP32 |
| `partitions.bin` | Tabela de partições |

---

## 4. Configuração Inicial

### 4.1 Primeiro Arranque (Modo AP)

Após o primeiro flash, o ESP32 cria um ponto de acesso:

| Parâmetro | Valor |
|-----------|-------|
| SSID | `SolarDiverter-XXXX` |
| Password | `12345678` |
| IP | `192.168.4.1` |

1. Ligue-se à rede WiFi do dispositivo
2. Abra o browser em `http://192.168.4.1`
3. Configure a rede WiFi doméstica
4. O dispositivo reinicia e liga à sua rede

### 4.2 Aceder ao Painel de Controlo

Após configuração WiFi:
- Descubra o IP via router ou mDNS: `http://solardiverter.local`
- Aceda ao painel web no browser

### 4.3 Configurações de Sistema

| Opção | Descrição | Default |
|-------|-----------|---------|
| **Nome do dispositivo** | Identificação na rede | SolarDiverter |
| **Idioma** | PT, EN, ES, FR, DE | PT |
| **Fuso horário** | Para agendamentos | WET (Portugal) |
| **Servidor NTP** | Sincronização hora | pool.ntp.org |
| **Timeout display** | Desligar OLED após X seg | 180 |

### 4.4 Configuração WiFi

| Opção | Descrição |
|-------|-----------|
| **SSID Principal** | Rede WiFi primária |
| **Password Principal** | Password da rede |
| **SSID Backup** | Rede WiFi alternativa |
| **Password Backup** | Password alternativa |
| **DHCP** | Obter IP automaticamente (recomendado) |
| **IP Estático** | IP fixo se DHCP desativado |
| **Gateway** | Router da rede |
| **DNS** | Servidor DNS |

---

## 5. Fontes de Dados de Energia

O SolarDiverter suporta várias fontes para obter dados de energia em tempo real.

### 5.1 Medidores Shelly (HTTP)

#### Shelly EM (Gen1) ✅ Testado
- **Protocolo:** HTTP/JSON
- **Configuração:** IP do Shelly EM
- **Dados:** Potência de rede instantânea

#### Shelly 3EM (Gen1) ✅ Testado
- **Protocolo:** HTTP/JSON
- **Dados:** Potência por fase (L1, L2, L3)
- **Modos de cálculo:**
  - **TOTAL** - Soma das 3 fases (padrão PT)
  - **FASE 1/2/3** - Apenas uma fase específica
  - **MÉDIA** - Média das 3 fases
- **Proteção de fase:** Limita PWM para não sobrecarregar fase do diverter

#### Shelly Pro 3EM (Gen2) ✅ Testado
- **Protocolo:** HTTP/RPC
- **API:** `/rpc/EM.GetStatus?id=0`

#### Shelly EM Gen3 🧪 Testing
- **Protocolo:** HTTP/RPC
- **API:** `/rpc/Shelly.GetStatus`

### 5.2 Inversores Modbus TCP

#### GoodWe ET/EH/BH (Híbrido) ✅ Testado
- **Porta:** 502
- **Registos:** Grid 35138, PV 35105, SOC 37007
- **Suporte bateria:** Sim

#### Solax X1 (WiFi) ✅ Testado
- **Porta:** 502
- **Suporte bateria:** Sim

#### Fronius Symo/Primo ✅ Testado
- **Protocolo:** HTTP Solar API
- **Suporte bateria:** Não (Symo) / Sim (GEN24)

#### Huawei SUN2000 🧪 Testing
- **Porta:** 502
- **Registos:** Grid 37113, PV 32080, SOC 37760
- **Nota:** Requer ligação ao AP do dongle

#### SolarEdge SE/StorEdge 🧪 Testing
- **Porta:** 1502 (SetApp) ou 502 (LCD)
- **Protocolo:** SunSpec
- **Nota:** Apenas 1 conexão simultânea

#### SMA Sunny Boy/Tripower 🧪 Testing
- **Porta:** 502
- **Nota:** Ativar Modbus TCP em Sunny Portal

#### FoxESS H1/H3 🧪 Testing
- **Porta:** 502
- **Slave ID:** 247
- **Nota:** Pode estar desativado em firmware >1.70

#### Growatt SPH/TL 🧪 Testing
- **Porta:** 502
- **Nota:** Requer ShineLink ou gateway

#### Victron Cerbo GX 🧪 Testing
- **Porta:** 502
- **Protocolo:** Modbus TCP + dbus

#### Sigenergy 🧪 Testing
- **Porta:** 502
- **Nota:** Registos 32-bit, SOC /10

### 5.3 Inversores Modbus RTU (RS485)

#### Solax X1 (RS485) ✅ Testado
- **Baud:** 9600
- **Pinos:** RX=GPIO16, TX=GPIO17

#### SDM120/DDS238 (Medidor) 🧪 Testing
- **Baud:** 9600
- **Protocolo:** Modbus RTU genérico

### 5.4 Outras Integrações

#### Onofre HAN (SSE) 
- Ponte para contadores inteligentes portugueses
- Dados em tempo real via Server-Sent Events

#### FreeDS (HTTP)
- Integração com projetos FreeDS existentes

#### MQTT Energy Source
- Subscrição de tópicos MQTT para dados de energia
- Tópicos configuráveis para grid, solar, battery, SOC

#### Simulado (Desenvolvimento)
- Geração de dados fictícios para testes

---

## 6. Modos de Operação

### 6.1 Modo OFF

- PWM desligado (0%)
- Segurança máxima
- Usar para manutenção

### 6.2 Modo AUTO

O modo principal de operação. O PWM é calculado automaticamente baseado no excedente solar.

**Algoritmo:**
```
Se excedente > 0:
    PWM = min(excedente / potencia_nominal, max_duty)
Se excedente < 0 (importar):
    PWM diminui gradualmente (rampa)
```

**Proteções automáticas:**
- ⚠️ **Data Timeout:** Se não receber dados durante 60s, PWM vai a 0
- 🔥 **Thermal Cutoff:** Se TRIAC > temp_max (65°C), PWM vai a 0
- 📊 **Peak Shaving:** PWM limitado para não exceder importação máxima

### 6.3 Modo MANUAL

- PWM fixo definido pelo utilizador (0-100%)
- Ignora excedente solar
- Útil para testes ou aquecimento forçado

### 6.4 Modo SCHEDULE (Auto com Agendamento)

- O agendamento sobrepõe o modo AUTO
- Durante o período definido, usa PWM fixo ou controlo de temperatura
- Fora do período, volta ao modo AUTO normal

---

## 7. Configuração de Sensores de Temperatura

### 7.1 Sensores DS18B20 Suportados

| Sensor | Função | Uso |
|--------|--------|-----|
| **Água** | Temperatura da água do termoacumulador | Controlo de temperatura |
| **TRIAC** | Temperatura do dissipador/TRIAC | Proteção térmica |
| **Ambiente** | Temperatura ambiente | Informativo |
| **Extra** | Sensor personalizado | Informativo |

### 7.2 Instalação dos Sensores

1. Todos os sensores ligam ao mesmo bus OneWire (GPIO 2)
2. Resistência de pull-up de 4.7kΩ entre DATA e VCC
3. Alimentação: 3.3V ou 5V (parasítica não recomendada)

### 7.3 Atribuição de Sensores

No primeiro arranque, os sensores são detetados automaticamente. Para atribuir manualmente:

1. Aceda a **Sistema** > **Sensores**
2. Cada sensor tem um endereço único (16 dígitos hex)
3. Associe cada endereço ao tipo de sensor

### 7.4 Cenários de Utilização

#### Cenário A: COM Sonda de Água

✅ **Protecção de temperatura ativa**
- Quando a água atinge `temp_max`, PWM vai a 0
- Quando a água desce abaixo de `temp_min`, PWM retoma
- Histerese configurável

#### Cenário B: SEM Sonda de Água

⚠️ **Apenas desvio de excedente**
- PWM calculado apenas pelo excedente solar
- Sem limite de temperatura
- Risco de sobreaquecimento se termóstato mecânico falhar
- **Recomendação:** Use sempre termóstato mecânico como backup

---

## 8. Agendamentos (Schedules)

O SolarDiverter suporta **4 agendamentos independentes** para controlo programado.

### 8.1 Parâmetros de Cada Schedule

| Parâmetro | Descrição | Exemplo |
|-----------|-----------|---------|
| **Ativo** | Ativar/desativar | ☑️ |
| **Hora início** | HH:MM | 02:00 |
| **Hora fim** | HH:MM | 06:00 |
| **PWM (%)** | Potência durante schedule | 70% |
| **Temp. mínima** | Retoma aquecimento | 45°C |
| **Temp. máxima** | Para aquecimento | 60°C |
| **Dias da semana** | Bitmask de dias | Seg-Sex |
| **Usar sensor temp.** | Usar controlo temp. | ☑️/☐ |

### 8.2 Opção "Usar Sensor de Temperatura"

Esta opção controla se o agendamento usa a sonda de temperatura:

#### ☑️ COM sensor de temperatura (use_temp_sensor = true)

**Se sensor OK:**
- Aquece até `temp_max` com PWM configurado
- Para quando atinge `temp_max`
- Retoma quando desce abaixo de `temp_min`

**Se sensor FALHAR (-127°C):**
- ⚠️ Aviso amarelo no Web UI e OLED
- PWM continua com valor fixo (sem controlo temp.)
- Operação degradada mas não para

#### ☐ SEM sensor de temperatura (use_temp_sensor = false)

- PWM fixo durante todo o período do schedule
- Não verifica temperatura
- Aquece "às cegas" até fim do horário
- **Útil para:** Sistemas sem sonda ou com termóstato mecânico externo

### 8.3 Exemplos de Agendamentos

#### Exemplo 1: Tarifa Bi-horária (Com Sonda)

| Schedule | Início | Fim | PWM | Temp | Dias | Usar Sonda |
|----------|--------|-----|-----|------|------|------------|
| 1 | 02:00 | 06:00 | 100% | 45-60°C | Todos | ☑️ |
| 2 | 12:00 | 16:00 | 70% | 50-65°C | Seg-Sex | ☑️ |

#### Exemplo 2: Aquecimento Forçado (Sem Sonda)

| Schedule | Início | Fim | PWM | Usar Sonda |
|----------|--------|-----|-----|------------|
| 1 | 06:00 | 07:00 | 50% | ☐ |

*Aquece 1h de manhã com 50% de potência, independente da temperatura.*

#### Exemplo 3: Horário Noturno Cruzando Meia-noite

| Schedule | Início | Fim | PWM | Nota |
|----------|--------|-----|-----|------|
| 1 | 23:00 | 05:00 | 80% | Cruza meia-noite |

### 8.4 Prioridade de Controlos

```
1. Proteção térmica TRIAC (máxima prioridade)
2. Data Timeout (sem dados = PWM 0)
3. Schedule ativo (sobrepõe AUTO)
4. Peak Shaving (limita importação)
5. Modo AUTO (cálculo de excedente)
```

---

## 9. Cenários de Utilização

### 9.1 Cenário Básico: Shelly EM + Termoacumulador

**Hardware:**
- ESP32
- Shelly EM no quadro elétrico
- Sonda DS18B20 no termoacumulador
- Módulo TRIAC/SSR

**Configuração:**
1. Fonte: `Shelly EM`
2. IP: `192.168.1.X` (IP do Shelly)
3. Modo: `AUTO`
4. Potência nominal: `2000W` (potência da resistência)
5. Sensor água: Atribuir endereço do DS18B20

**Funcionamento:**
- Excedente solar → PWM aumenta
- Água atinge 60°C → PWM para
- Importação da rede → PWM diminui

---

### 9.2 Cenário Avançado: Inversor Híbrido + 2 Resistências

**Hardware:**
- ESP32
- Inversor GoodWe ET com bateria
- 2x Resistências de 2000W
- 2x Sondas DS18B20

**Configuração:**
1. Fonte: `GoodWe ET/EH`
2. IP: `192.168.1.X` (IP do inversor)
3. Porta: `502`
4. Canal 0: `Resistência 1` - 2000W, GPIO 25
5. Canal 1: `Resistência 2` - 2000W, GPIO 26
6. Peak Shaving: `3000W` (limite importação)
7. Phase Shift: `Ativado` (desfasamento entre canais)

**Funcionamento:**
- Excedente distribui pelos 2 canais
- Desfasamento reduz picos de corrente
- Se importação > 3000W, reduz PWM automaticamente

---

### 9.3 Cenário Trifásico: Shelly 3EM + Proteção de Fase

**Hardware:**
- ESP32
- Shelly 3EM
- Termoacumulador na fase L2

**Configuração:**
1. Fonte: `Shelly 3EM`
2. IP: `192.168.1.X`
3. Modo de fase: `TOTAL` (soma das 3 fases)
4. Fase do diverter: `L2`
5. Potência máx. fase: `3680W` (16A × 230V)
6. Proteção de fase: `Ativada`

**Funcionamento:**
- Excedente calculado pelo total das 3 fases
- PWM limitado para não ultrapassar 3680W na fase L2
- Evita disparar o disjuntor da fase

---

### 9.4 Cenário sem Monitorização: Apenas Schedules

**Hardware:**
- ESP32
- Termoacumulador com termóstato mecânico

**Configuração:**
1. Fonte: `Simulated` ou nenhuma
2. Modo: `OFF` (ou AUTO com dados simulados)
3. Schedule 1: 02:00-06:00, 100%, sem sensor temp.
4. Schedule 2: 14:00-16:00, 50%, sem sensor temp.

**Funcionamento:**
- Liga nos horários definidos com PWM fixo
- Termóstato mecânico controla temperatura máxima
- Sem otimização de excedente (apenas horário)

---

### 9.5 Cenário MQTT: Integração Home Assistant

**Configuração MQTT:**
1. Broker: `192.168.1.X` (IP do Home Assistant)
2. Porta: `1883`
3. Utilizador/Password: Credenciais MQTT
4. Ativar: `☑️ Enabled`

**Tópicos disponíveis:**
| Tópico | Descrição |
|--------|-----------|
| `solardiverter/status` | Estado JSON completo |
| `solardiverter/pwm` | Valor PWM atual |
| `solardiverter/temperature` | Temperaturas |
| `solardiverter/cmd/mode` | Comando modo (OFF/AUTO/MANUAL) |
| `solardiverter/cmd/pwm` | Comando PWM (0-100) |

---

## 10. Configurações Avançadas

### 10.1 Peak Shaving

Limita a importação máxima da rede elétrica.

| Parâmetro | Descrição | Default |
|-----------|-----------|---------|
| **Max Grid Power** | Limite de importação (W) | 4000 |

**Funcionamento:**
- Se grid_power + load_power > max_grid_power
- PWM é reduzido para manter dentro do limite
- Evita disparar o contador/disjuntor

### 10.2 Configuração PWM por Canal

Cada canal PWM tem parâmetros independentes:

| Parâmetro | Descrição | Default |
|-----------|-----------|---------|
| **Ativo** | Canal ativo/inativo | Canal 0 ativo |
| **Min Duty** | PWM mínimo (%) | 0% |
| **Max Duty** | PWM máximo (%) | 100% |
| **Rampa** | Tempo de transição (ms) | 1000 |
| **Potência** | Potência nominal (W) | 2000 |
| **Frequência** | Frequência PWM (Hz) | 10 |
| **Nome** | Identificação | "Resistencia X" |

### 10.3 Proteção Térmica TRIAC

| Parâmetro | Descrição | Default |
|-----------|-----------|---------|
| **Temp. máx. TRIAC** | Limite de temperatura | 65°C |

**Funcionamento:**
- Sensor DS18B20 no dissipador do TRIAC
- Se temp > 65°C, PWM = 0 (proteção ativa)
- Aviso 🔥 no Web UI e OLED
- Retoma quando temp < 60°C (histerese)

### 10.4 Data Timeout

| Parâmetro | Valor |
|-----------|-------|
| **Timeout** | 60 segundos |

Se não receber dados da fonte de energia durante 60s:
- PWM vai a 0 por segurança
- Aviso ⚠️ no Web UI
- Retoma automaticamente quando dados voltarem

### 10.5 Autenticação Web

| Parâmetro | Default |
|-----------|---------|
| **Ativo** | Desativado |
| **Utilizador** | admin |
| **Password** | (vazio) |

### 10.6 IP Estático

Para desativar DHCP e usar IP fixo:

1. Desmarcar `DHCP`
2. Configurar:
   - IP: `192.168.1.100`
   - Gateway: `192.168.1.1`
   - Subnet: `255.255.255.0`
   - DNS: `8.8.8.8`

---

## 11. Resolução de Problemas

### 11.1 LED de Status

| Padrão LED | Significado |
|------------|-------------|
| Piscar rápido | Safe Mode / Erro |
| Piscar lento | Modo AP (configuração) |
| Fixo | WiFi conectado |
| Pulsar | Operação normal (heartbeat) |

### 11.2 Problemas Comuns

#### WiFi não conecta
1. Verificar SSID e password
2. Verificar se rede 2.4GHz (ESP32 não suporta 5GHz)
3. Aproximar o ESP32 do router
4. Usar rede de backup

#### Sem dados de energia
1. Verificar IP da fonte de energia
2. Verificar se Modbus TCP está ativo no inversor
3. Verificar porta (502, 1502, etc.)
4. Verificar slave ID

#### PWM não funciona
1. Verificar modo (não pode estar OFF)
2. Verificar se há excedente (modo AUTO)
3. Verificar proteção térmica
4. Verificar data timeout

#### Temperaturas -127°C
- Sensor DS18B20 desligado ou com mau contacto
- Verificar ligações: VCC, GND, DATA
- Verificar resistência pull-up 4.7kΩ
- Sensor danificado

#### Display OLED não funciona
1. Verificar ligações I2C (SDA=GPIO4, SCL=GPIO15)
2. Verificar endereço I2C (0x3C ou 0x3D)
3. Verificar se display é SSD1306

### 11.3 Reset de Fábrica

**Método 1: Botão físico**
- Pressionar botão GPIO0 durante 10 segundos no arranque

**Método 2: API**
```
POST /api/factory-reset
```

**Método 3: Reflash**
- Apagar flash e reinstalar firmware

### 11.4 Logs e Debug

Aceda à porta série (115200 baud) para ver logs em tempo real:

```bash
pio device monitor -b 115200
```

### 11.5 Suporte

- **GitHub Issues:** Reportar bugs
- **Documentação:** Ver pasta `docs/`
- **FAQ:** Ver ficheiro `FAQ.md`

---

## Tabela de Referência Rápida

### Fontes de Energia Suportadas

| Marca | Modelo | Protocolo | Estado |
|-------|--------|-----------|--------|
| Shelly | EM Gen1 | HTTP | ✅ Testado |
| Shelly | 3EM Gen1 | HTTP | ✅ Testado |
| Shelly | Pro 3EM Gen2 | HTTP/RPC | ✅ Testado |
| Shelly | EM Gen3 | HTTP/RPC | 🧪 Testing |
| GoodWe | ET/EH/BH | Modbus TCP | ✅ Testado |
| Solax | X1 RS485 | Modbus RTU | ✅ Testado |
| Solax | X1 WiFi | Modbus TCP | ✅ Testado |
| Fronius | Symo/Primo | HTTP | ✅ Testado |
| Huawei | SUN2000 | Modbus TCP | 🧪 Testing |
| SolarEdge | SE/StorEdge | Modbus TCP | 🧪 Testing |
| SMA | Sunny Boy | Modbus TCP | 🧪 Testing |
| FoxESS | H1/H3 | Modbus TCP | 🧪 Testing |
| Growatt | SPH/TL | Modbus TCP | 🧪 Testing |
| Victron | Cerbo GX | Modbus TCP | 🧪 Testing |
| Sigenergy | Híbrido | Modbus TCP | 🧪 Testing |
| Deye | Híbrido | Modbus TCP via logger Solarman (V5) | 🧪 Testing |
| Onofre | HAN Bridge | HTTP/SSE | ✅ Testado |
| FreeDS | - | HTTP | ✅ Testado |
| MQTT | Custom | MQTT | ✅ Testado |
| SDM120 | Medidor | Modbus RTU | 🧪 Testing |

### Checklist de Instalação

- [ ] Flash do firmware
- [ ] Flash do filesystem
- [ ] Configurar WiFi
- [ ] Configurar fonte de energia
- [ ] Atribuir sensores de temperatura
- [ ] Configurar potência nominal
- [ ] Testar modo MANUAL
- [ ] Testar modo AUTO
- [ ] Configurar schedules (opcional)
- [ ] Configurar MQTT (opcional)
- [ ] Ativar autenticação (opcional)

---

*Manual SolarDiverter v1.0.3 - Março 2026*
