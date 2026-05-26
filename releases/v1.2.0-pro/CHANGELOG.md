# Changelog — SolarDiverter

## v1.2.0-pro (Stable) — 29 April 2026

### ✨ New Features
- **Cascata Multi-Canal (Multi-Channel Cascade)**: Distribuição automática do excedente solar por múltiplas cargas em sequência. Quando o canal 1 atinge o limiar de transbordo (`spillover_on_pct`, default 90%), o excedente passa para o canal 2, depois para o 3 e 4. Permite controlar até 4 cargas independentes (ex.: cilindro → climatização → carro elétrico → bomba de piscina).
- **Histeresse anti-oscilação**: Cada canal tem dois limiares — `spillover_on_pct` (90% default) e `spillover_off_pct` (80% default), evitando ligar/desligar repetidamente perto do ponto de transbordo.
- **Ordem de cascata configurável** via Web UI: o utilizador define a sequência de prioridade dos canais (1 → 4) sem mexer em hardware.
- **Por-canal**: nome, potência nominal (W), duty máximo, ordem na cascata, limiar ON %, limiar OFF % — tudo configurável via interface web (aba **Canais PWM**).
- **6 idiomas**: traduções completas para PT/EN/ES/FR/DE/IT da nova UI de cascata.

### 🛡️ Compatibilidade & Prioridades
- **Backwards-compatible**: `cascade_enabled = false` por defeito → comportamento idêntico a v1.1.x (apenas Canal 1 é controlado).
- **Schedules** continuam a sobrepor-se à cascata no canal alvo do agendamento (sem alteração).
- **Min Temp Safety** mantém prioridade absoluta (nível 6) sobre cascata e AUTO (nível 10).
- **Peak Shaving** e **Battery Priority** aplicam-se ANTES da distribuição em cascata — primeiro decide-se o `current_duty_` global, depois espalha-se pelos canais.

### 🔧 Technical
- Novos campos persistidos em `/config.json` SPIFFS: `pwm_cascade_enabled` (bool) e por-canal `order` (1–4), `spillover_on_pct` (10–100), `spillover_off_pct` (0–99).
- Endpoints HTTP `GET/POST /config` actualizados com os novos campos no array `pwm_channels[]`.
- Centralização: novo helper `LoadControl::applyDutyAll()` substitui todas as 15 chamadas `pwm_driver_->setDuty(current_duty_)` no AUTO path — single source of truth para distribuição multi-canal.
- Bumped: `SOLARDIVERTER_VERSION_MAJOR/MINOR/PATCH 1/2/0`, `SOLARDIVERTER_VERSION "1.2.0-pro"` em `pro/include/version.h`.

### 📦 Deployment
- Pasta: [releases/v1.2.0-pro/](releases/v1.2.0-pro/) — `firmware_pro.bin` (1,235,856 B / 39% Flash), `spiffs.bin` (917,504 B), `flash.bat`, `erase.bat`, `esptool.exe`.
- ZIP: [releases/v1.2.0-pro.zip](releases/v1.2.0-pro.zip).
- **Migração**: configuração existente é totalmente preservada. Após `Save All` no novo firmware, os campos de cascata ficam gravados com defaults seguros (`cascade_enabled=false`).

---

## v1.1.3-pro (Stable) — 26 April 2026

### 🐛 Bug Fixes
- **NVS persistence (CRÍTICO)**: `source.profile_id` (marca/modelo do inversor) agora é gravado e restaurado em NVS via novo par `setStr/getStr "src_profile"` em `pro/include/nvs_config.h`. Antes, após reinício, o dropdown da UI mostrava "-- Selecione a marca --" mesmo quando a fonte de dados estava operacional.
- **TCP socket leak (HTTP drivers)**: Corrigido em todos os drivers HTTP (`shelly_http`, `shelly_gen3`, `shelly_3em`, `shelly_pro`, `fronius`, `freeds`, `freepocket`, `easyhan`, `enphase_envoy`). Agora todos têm `client.setTimeout(2000)`, `http.setTimeout(2000)` e `client.stop()` em todos os caminhos de saída — elimina esgotamento de sockets após uptime prolongado.

### 🛡️ Safety
- **Modo Prioridade Bateria** agora ON por defeito de fábrica (`config.h`, `config_manager.h`, `nvs_config.h`). Evita descarga acidental da bateria em sistemas híbridos no primeiro arranque.

### 🎨 UI / UX
- **Configuração da fonte**: Campos *Porta* e *Modbus ID* (principal + PV1 + PV2) ocultos por defeito — só visíveis para protocolos Modbus/SunSpec.
- **Modbus Scanner**: Encapsulado em `<details><summary>` colapsado por defeito.
- **Aba Sensores**: 5 sub-secções com fundos coloridos e bordas laterais (azul / verde / âmbar / lilás) para separação visual clara.
- **Aba Rede**: 3 blocos coloridos (azul=WiFi, verde=DHCP/IP, âmbar=DNS) seguindo o mesmo padrão.

### 🔧 Technical
- Bumped: `SOLARDIVERTER_VERSION_PATCH 3`, `SOLARDIVERTER_VERSION "1.1.3-pro"` em `pro/include/version.h`.
- Sem migração necessária — NVS legado continua válido; após `Save All`, o `src_profile` fica gravado.
- Build: PlatformIO `espressif32 6.12.0`, ArduinoJson 7.4.2, partição `huge_app.csv` (3MB app / 1MB SPIFFS).

### 📦 Deployment
- Pasta: [releases/v1.1.3-pro/](releases/v1.1.3-pro/) — `firmware_pro.bin` (1,232,576 B), `spiffs.bin` (917,504 B), `flash.bat`, `esptool.exe`, `data/`.
- ZIP: [releases/v1.1.3-pro.zip](releases/v1.1.3-pro.zip) (≈7.0 MB).
- Validado em ESP32 PRO @ COM4 — firmware + SPIFFS gravados com sucesso.

---

## v1.1.2 (Stable) — 23 April 2026

### 🐛 Bug Fixes
- **Schedules**: Corrigido problema onde checkbox "Usar sensor temp." revertia para ativado após guardar
- **SPIFFS persistence**: Campos `use_temp_sensor` e `channel_id` agora persistem corretamente no SPIFFS

### ⭐ New Features  
- **Multi-Channel PWM**: Seletor de canal (Canal 1-4) em cada schedule individual
  - Canal 1 = GPIO 25 (Geral), Canal 2 = GPIO 26, Canal 3 = GPIO 33, Canal 4 = GPIO 5
  - Configuração unificada nos schedules — Canal 1 removido da seção multi-canal para evitar duplicação
- **SMA WebConnect HTTP Authentication**: 
  - Campo porta agora configurável (9080 por defeito ou 80 para firmware antigo)
  - Suporte completo para login WebConnect (`User`/`Installer` + password)
  - Session management automático — re-login em caso de expiração da sessão
- **UI Polish**: Canal 1 (Geral) oculto na seção "Canais PWM Adicionais (2–4)" para eliminar confusão com "Parâmetros de Controlo"

### 🔧 Technical
- **Config chain**: `use_temp_sensor` e `channel_id` agora salvam/carregam via config.h → config_manager.h → http_server.cpp → script.js
- **Load control**: `processSchedules()` agora usa `setDuty(channel_id, duty)` em vez de `setDuty(duty)` genérico
- **SMA driver**: Login via POST `/dyn/login.json`, dados via POST `/dyn/getDashValues.json?sid=<session>`

### 📦 Deployment
- LITE: Totalmente sincronizado com PRO nas funcionalidades base
- PRO: Funcionalidades PRO específicas mantidas (multi-canal, activação, etc.)
- Ambos testados e prontos para upload via COM4

---

# Changelog — SolarDiverter v1.0.3 → v1.1.1

## 1. Arquitectura & Refactoring

### Camada de Abstração de Fontes de Energia
- **NOVO**: Interface plugável `EnergySource` com API padronizada — substitui fontes Shelly EM/3EM hardcoded
- **NOVO**: `SourceFactory` cria fontes dinamicamente a partir da configuração — selecção por dropdown no WebUI
- **NOVO**: `EnergySourceCapabilities` — cada fonte declara o que fornece (export, PV, SOC, ESS, dados por fase)
- **NOVO**: Rastreio de frescura de dados (`getLastUpdateMs()`) para fontes lentas
- **NOVO**: Métodos por fase (`getPhase1Power()`, etc.) e cálculo de margem por fase

### Novo Módulo DiverterLogic
- **NOVO**: `DiverterLogic::calculateDiverterPower()` — algoritmo hierárquico de 4 níveis:
  - Nível 4: Limite dinâmico de carga da bateria (`max_charge_power`)
  - Nível 3: Potência ESS disponível (monitorização de potência da bateria)
  - Nível 2: SOC-only (SOC > 95%)
  - Nível 1: Exportação de rede apenas (fallback universal)
- Protecção contra descarga de bateria em todos os níveis

### Sistema de Config Dual NVS/SPIFFS
- **NOVO**: Classe `NVSConfig` — armazenamento NVS atómico para definições críticas (WiFi, MQTT, PWM)
- **NOVO**: `ConfigManager` — estratégia dual: NVS primeiro (mais fiável), SPIFFS como fallback
- **NOVO**: Saves limitados em taxa (`CONFIG_SAVE_MIN_INTERVAL_MS = 2000`) para evitar desgaste da flash
- **NOVO**: Auto-reconstrução do SPIFFS a partir do NVS se JSON corrompido

### Logging Centralizado
- **NOVO**: Buffer circular `LogBuffer` — 50×128 chars fixos, zero fragmentação de heap
- **NOVO**: Timestamps com NTP nos logs (fallback para `millis()`)
- **NOVO**: Filtragem por nível (`LOG_ERROR`, `LOG_WARN`, `LOG_INFO`, `LOG_DEBUG`)
- **NOVO**: Nível de produção via build flag: `-D LOG_LEVEL_RELEASE=1` (apenas WARN+ERROR)

### Sistema de Activação
- **NOVO** (LITE): Activação Ed25519 via `lite_activation.h` — verificação de assinatura libsodium contra Chip ID
- **NOVO** (PRO): Equivalente `pro_activation.h`
- Chaves de activação persistem no NVS entre reflashes

---

## 2. Integrações de Fontes de Energia (3 → 27+)

A v1.0.3 suportava apenas **Shelly EM**, **Shelly 3EM** e **Modbus RTU inverter**. A v1.1.1 adiciona:

### Contadores Shelly
| Fonte | Protocolo |
|---|---|
| Shelly EM (Gen1) | HTTP |
| Shelly Pro 3EM (Gen2) | HTTP |
| Shelly Gen3 | HTTP |
| Shelly 3EM (com fases) | HTTP |

### Inversores Modbus TCP
| Fonte |
|---|
| FoxESS |
| Growatt |
| Solax TCP |
| GoodWe |
| Sigenergy |
| Solis/Ginlong TCP |
| Huawei SUN2000 |
| SolarEdge (SunSpec) |
| SMA Sunny Boy/Tripower |
| Generic Modbus TCP |

### Contadores Modbus RTU
| Fonte |
|---|
| SDM120/DDS238 |
| Solax RTU |
| Solis RTU |

### Integrações HTTP
| Fonte |
|---|
| Fronius Solar API |
| FreeDS |
| FreePocket (Solax) |
| Solax Cloud |
| Enphase Envoy (v5+v7 JWT) |
| EasyHAN |
| Onofre HAN (SSE) |

### Outros
| Fonte |
|---|
| MQTT Energy Source (subscrição de tópicos para rede/solar/bateria/SOC) |
| Simulated (testes) |

### Base de Dados de Perfis de Inversores
- **NOVO**: `inverter_profiles.json` — base de dados JSON com marcas, modelos, tipos de ligação, portas por defeito e dicas
- Selecção por dropdown em cascata no WebUI (Marca → Modelo → preenche IP/porta/Modbus ID automaticamente)

---

## 3. Novas Funcionalidades — LITE

| Funcionalidade | Detalhes |
|---|---|
| **Perfis multi-inversor** | Selecção de 27+ marcas via dropdown no WebUI |
| **Protecção por fase** | Antes exclusivo PRO; agora disponível na LITE via Shelly 3EM |
| **Prioridade de Bateria (ON por defeito)** | Desvia apenas energia que iria para a rede |
| **i18n — 6 idiomas** | PT, EN, ES, FR, DE, IT via sistema `data-i18n` |
| **Selector de fuso horário** | Dropdown Região/Cidade com string TZ POSIX automática |
| **WiFi backup SSID** | Fallback automático para WiFi secundário após 2 falhas de reconexão |
| **IP Estático / DHCP** | Configuração manual de IP/gateway/subnet/DNS |
| **Autenticação HTTP** | Username/password para acesso ao WebUI |
| **Protecção brute-force** | 3 falhas → lockout de 25s, delay de 2s por falha |
| **Rate limiting** | Máximo de 25 req/s com protecção DoS |
| **Portal cativo** | Auto-redirect em modo AP (detecção de probes Android/iOS/Windows) |
| **Setup de first-boot** | `firstboot.flag` → redirect para `setup.html` |
| **Ficheiros gzip** | HTML/CSS/JS comprimidos servidos do SPIFFS |
| **OTA firmware + SPIFFS** | Upload de firmware e filesystem via web |
| **Timeout de dados** | PWM → 0 após 60s sem leituras de energia |
| **Monitorização de erros da fonte** | Contagem de falhas consecutivas |
| **Temp mínima (Legionella)** | Temp mínima configurável com histerese e PWM forçado |
| **Bandas de temperatura** | Modos AUTO e MANUAL respeitam bandas min/max de temp da água |
| **Agendamentos por dia da semana** | Bitmask de dias activos por slot de agendamento |
| **Toggle sensor temp por agendamento** | Activar/desactivar controlo de temperatura por agendamento |
| **Sensores extra de temperatura** | Até 6 sensores (water, triac, env, extra, extra2, extra3) |
| **Flags de saúde dos sensores** | Detecção de erro por sensor |
| **Frequência PWM por canal** | Frequência independente por canal PWM |
| **Carga nominal por canal (W)** | Para estimativa precisa de energia |
| **MQTT HA Discovery** | Criação automática de entidades: sensors, binary sensors, selects, numbers |
| **Comandos MQTT** | Controlo remoto via MQTT (set mode, PWM, etc.) |
| **Display com 3 páginas** | Energia → Temperaturas → Info (versão, chip ID) |
| **Display timeout** | Tempo configurável de desligar ecrã (defeito 180s) |
| **Password WiFi AP** | Modo AP agora requer password `12345678` (antes aberto) |
| **Campos Modbus TCP genérico** | Registos configuráveis: grid_reg, pv_reg, soc_reg, etc. |
| **Suporte Modbus trifásico** | `phase_count`, `grid_reg_l2/l3`, `load_reg/l2/l3` para Victron e similares |
| **Inversão sinal bateria** | Toggle para inversores com convenção invertida |
| **WiFi scan assíncrono** | Scan não-bloqueante com resultados em cache |

---

## 4. Funcionalidades Exclusivas PRO

| Funcionalidade | Detalhes |
|---|---|
| **4 canais PWM com desfasamento** | Phase shift automático entre canais (GPIO 25, 26, 33, 5) |
| **Histórico de Energia** | 48h horário + 30 dias diário com persistência NVS + histórico SOC (48×30min) + histórico potência (192×15min) |
| **Gestão Tarifária** | Bi-horário / Tri-horário, aquecimento forçado em vazio, limitação PWM em ponta |
| **Boost Mode MQTT** | Boost temporizado de PWM com restauro automático |
| **Modbus Scanner** | Auto-descoberta de dispositivos e registos Modbus TCP com detecção heurística |
| **Modbus Universal Source** | Mapeamento de registos configurável via JSON |
| **Detecção termostato saturado** | Detecta quando resistência está cheia (PWM alto + exportação ou bateria cheia) |
| **Tracking de consumo da casa** | Leitura directa de consumo via fontes que o fornecem (ex: Victron) |
| **OTA** | **NOVO na v1.1.1 PRO** — não disponível na v1.0.3 PRO. Partição alterada de `huge_app` (3MB, sem OTA) para 1.5MB com OTA |

---

## 5. Alterações WebUI

| Alteração |
|---|
| **Navegação por tabs**: Status, Meters, Power, Temperature, MQTT, Network, System, Logs |
| **Sistema de tradução i18n** via atributos `data-i18n` e JSON de idiomas |
| **Selector de idioma** no tab Sistema com bandeiras de país 🇵🇹🇬🇧🇩🇪🇪🇸🇫🇷🇮🇹 |
| **Selector de fuso horário**: Região → Cidade com string TZ POSIX automática |
| **Selector de perfil de inversor**: Marca → Modelo em cascata |
| **Página de setup WiFi** (`setup.html`) para portal cativo de first-boot |
| **Campos DHCP/IP estático** |
| **Campos WiFi backup SSID** |
| **Banners de alerta em tempo real**: timeout de dados, corte térmico, agendamento activo, erro de fonte, falha de sensor |
| **Secção de config de segurança de temperatura** (temp mínima Legionella) |
| **Controlos de bandas de temperatura** para modos AUTO/MANUAL |
| **Campos avançados Modbus TCP genérico** (endereços de registo, escala, endianness, FC) |

---

## 6. Alterações na Estrutura de Configuração

| Estrutura | Mudança |
|---|---|
| `WiFiConfig` | **NOVO**: `ssid_backup`, `password_backup`, `dhcp`, `static_ip`, `gateway`, `subnet`, `dns1`, `dns2` |
| `Shelly3EMConfig` | **NOVO**: `phase_mode`, `diverter_phase`, `diverter_phase_max_w`, `phase_protection_enabled` |
| `EnergySourceConfig` | **INTEIRAMENTE NOVO**: 30+ campos para tipo, profile_id, IP, porta, Modbus ID, registos genéricos, escala, pinos RTU, tópicos MQTT, config de fases, inversão de sinal bateria, opções 32-bit/swap/endian |
| `AuthConfig` | **NOVO struct**: `enabled`, `username`, `password` |
| `PWMChannelConfig` | **NOVO struct**: por canal `enabled`, `min/max_duty`, `ramp_time_ms`, `mode`, `manual_duty`, `rated_load_w`, `frequency`, `name` |
| `PWMConfig` | **REESTRUTURADO**: agora contém `PWMChannelConfig channels[]` (1 para LITE, 4 para PRO) |
| `SensorConfig` | **EXPANDIDO**: `extra2_id/name`, `extra3_id/name` adicionados |
| `ScheduleConfig` | **NOVOS campos**: `days` (bitmask dia-da-semana), `use_temp_sensor` |
| `SystemConfig` | **NOVOS campos**: `language`, `ntp_server`, `timezone`, `display_timeout_s`, `auto_temp_band_*`, `manual_temp_band_*`, `min_temp_enabled/water/hysteresis/pwm`, `battery_priority_mode`, `battery_discharge_threshold_w` |
| `SystemConfig` (PRO) | **ADICIONAL**: `TariffConfig tariff`, `thermostat_detect_enabled`, `min_battery_soc` (defeito 80% vs 0% na LITE) |
| `PowerData` | **NOVOS campos**: `phase1/2/3_power_w`, `has_phase_data`, `phase_margin_w`, `house_power_w` (PRO) |
| `SensorData` | **NOVOS campos**: `temp_extra2`, `temp_extra3`, flags `*_sensor_error`, `sensors_found` |

---

## 7. Build System & Deployment

| Alteração | Detalhes |
|---|---|
| **LTO activado** (LITE) | `-flto` para Link-Time Optimization |
| **Build flags** | `FIRMWARE_LITE=1` / `FIRMWARE_PRO=1` para compilação condicional |
| **Partição PRO alterada** | `huge_app.csv` (3MB, sem OTA) → partição padrão (1.5MB + OTA) |
| **Scripts de flash** | `esptool.exe` + `flash.bat` + `erase.bat` incluídos nos pacotes de release |
| **`firstboot.flag`** | Incluído na imagem SPIFFS; activa portal cativo no primeiro boot |
| **Empacotamento de releases** | Binários pré-compilados em `releases/v1.1.1-{lite,pro}-beta/` |
| **Scripts de compressão** | `compress_lite.py`, `compress_pro.py` para gzip de web assets |

---

## 8. Melhorias de Segurança

| Funcionalidade | Detalhes |
|---|---|
| **Autenticação HTTP** | Username/password opcional para WebUI |
| **Lockout brute-force** | 3 falhas → lockout 25s, delay 2s por tentativa falhada, janela rolling de 5min |
| **Rate limiting** | Máximo 25 req/s, protecção DoS |
| **Sanitização de input** | `sanitizeString()` em todos os inputs HTTP |
| **Auth obrigatória para OTA** | Uploads rejeitados sem credenciais válidas |
| **Password AP WiFi** | Modo AP alterado de aberto para WPA2 (`12345678`) |
| **Activação Ed25519** | Verificação criptográfica de licença via libsodium |

---

## 9. Segurança & Fiabilidade

| Funcionalidade | Detalhes |
|---|---|
| **Timeout de dados** | PWM → 0 após 60s sem leituras; auto-recuperação quando dados retomam |
| **Tracking de erros da fonte** | Contador de falhas consecutivas; visível no WebUI |
| **Corte térmico** | Sobreaquecimento TRIAC → PWM off com alerta no WebUI |
| **Falha de sensor em agendamento** | Fallback para PWM fixo se sensor falha durante aquecimento agendado |
| **Prevenção de descarga de bateria** | Verificações multi-nível impedem drenagem da bateria via diverter |
| **Detecção de validade de potência de bateria** | Após 30 leituras zero consecutivas (~30s), assume sem suporte de bateria |
| **EMA assimétrica para bateria** | Resposta rápida a descarga (α=0.7), lenta a carga (α=0.2) |
| **Análise de tendência** | Buffer circular de 6 amostras para ajuste preditivo de PWM |
| **Watchdog** | Watchdog hardware com timeout de 10s |
| **Escrita NVS atómica** | Falha de energia durante save preserva config válida anterior |
| **Temperatura mínima de segurança** | Protecção Legionella configurável com histerese |
