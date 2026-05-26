# Changelog - SolarDiverter PRO

## [1.3.2] - 2026-05-04

### Resumo
Correção crítica do driver **SMA WebConnect HTTP** (Sunny Boy / Tripower).
A integração existente ficava offline em firmwares modernos e marcava o
inversor como "com erro" sempre que estava a dormir (à noite).

### Correções
- **Endpoint correcto para firmwares modernos**: o driver usava
  `/dyn/getValues.json` com fallback para `/dyn/getDashValues.json`, mas
  ambos devolvem `{"err":404}` em firmwares Sunny Boy 2.5/3.6 recentes.
  O endpoint funcional é `/dyn/getAllOnlValues.json`. A cadeia de
  fallback agora é:
  1. `/dyn/getAllOnlValues.json` (firmware moderno — confirmado)
  2. `/dyn/getValues.json` (Tripower antigo)
  3. `/dyn/getDashValues.json` (legacy público)
- **Body do POST simplificado**: `{"destDev":[]}` (compatível com todos
  os endpoints), em vez do antigo `{"destDev":[],"keys":[...]}` que só
  era aceite pelo `getValues.json`.
- **Inversor a dormir já não conta como falha**: à noite o SMA devolve
  `null` em todos os OIDs de potência. O driver passou a interpretar
  isto como `0 W` (em vez de incrementar `consecutive_failures_` e
  declarar a fonte offline ao fim de 3 ciclos).

### Confirmação Operacional
- Login via `POST /dyn/login.json` com `{"right":"istl","pass":"..."}` →
  retorna `{"result":{"sid":"..."}}`.
- Modbus TCP do SMA continua bloqueado externamente (ports 502/503/1502/4502
  fechados) — para acesso remoto, **só HTTP**.
- IP local típico Sunny Boy 2.5: `192.168.1.108`.

### Estatísticas de Build
- **Firmware Size**: 1 248 560 bytes (~1.19 MB) — Flash 79.0% de 1.5 MB
- **SPIFFS Size**: 917 504 bytes (896 KB)
- **RAM Usage**: 80 548 bytes (24.6% de 327 680)

---

## [1.3.1] - 2026-05-04

### Resumo
Versão de manutenção sobre a 1.3.0-OTA, focada em correcções de UI do Energy Flow,
robustez do factory reset e melhorias na deteção de sondas de temperatura.

### Novas Funcionalidades
- **Sondas DS18B20 Extra 4 e Extra 5**: agora visíveis no Energy Flow, totalizando
  até 8 sondas mostradas em simultâneo (água, triac, ambiente, extra 1–5).
- **Painel de temperaturas dedicado**: as temperaturas migraram para uma coluna
  própria à esquerda do diagrama, evitando que muitos sensores desformatem o flow.
- **Bandeira `*_sensor_configured`** no endpoint `/status`: o frontend deixa de
  inferir o estado da sonda pelo valor lido (que podia ser `0 °C` legítimo) e usa
  agora a flag explícita do firmware para decidir se mostra ou esconde a caixa.

### Alterações
- **Energy Flow mais compacto**: removido o cabeçalho redundante "Canais PWM"
  e os canais foram aproximados do diagrama.
- **Layout responsivo coerente**: as media queries de `@media (max-width: 768px)`
  e `@media (max-width: 400px)` voltam a alinhar-se com o `grid-template-areas`
  (5 colunas × 3 linhas) — a linha "Casa → Diverter" deixa de aparecer vertical.
- **Default `data_source`**: o enum legado `DataSourceType` passa de `SHELLY_EM`
  para `NONE`, ficando consistente com a fonte ativa por defeito (Simulated).

### Correções
- **Sondas restauram após Ctrl+F5**: corrigido `TypeError` em `updateModelBadges()`
  que abortava o `loadConfig()` antes de chamar `restoreSensorSelections()`.
- **Sensor "ambiente" fantasma após reset**: deixa de aparecer no Energy Flow
  enquanto o utilizador não configura uma sonda real.
- **Routing de temperatura por canal**: confirmado funcionamento via
  `temp_sensor_role` (water/triac/env/extra/extra2-5) com mapeamento correto.
- **Temperatura "ERR!"**: agora prevalece sobre a leitura quando há erro de
  comunicação com a sonda.

### Segurança / Fiabilidade
- **Factory Reset Web também limpa NVS**: o endpoint `POST /factory_reset` passa
  a invocar `NVSConfig::erase()` antes de `resetToDefaults()` + `save()`,
  garantindo que as configurações críticas em NVS (incluindo `src_type`) voltam
  realmente aos valores de fábrica.

### Estado por defeito após instalação ou factory reset
| Item | Valor |
|---|---|
| Medidor de energia | **Simulated** (`source.type = "simulated"`) |
| `data_source` (legado) | `NONE` |
| Shelly EM / 3EM / Inversor / Onofre HAN | Desativados |
| MQTT | Desativado, sem broker/tópicos definidos |
| Sondas DS18B20 | Nenhuma sonda atribuída |
| Canais PWM | Apenas Canal 1 ativo (modo OFF) |

### Estatísticas de Build
- **Firmware Size**: 1 248 512 bytes (~1.21 MB) — Flash 79.0% de 1.5 MB
- **SPIFFS Size**: 917 504 bytes (896 KB)
- **RAM Usage**: 80 548 bytes (24.6% de 327 680)

### Como Atualizar
- **Desde v1.3.0-OTA**: OTA via Web UI (Sistema → Atualizações OTA), enviar
  `firmware_pro.bin` e depois `spiffs.bin`.
- **Desde v1.2.0 ou anterior**: flash USB completo com `flash.bat COMx`
  (mudança de tabela de partições obriga a flash total).

---

## [1.3.0-OTA] - 2026-05-02

### **MAJOR: Suporte OTA (Over-The-Air Updates)**

#### Novas Funcionalidades
- **OTA Updates via WiFi**: Atualize firmware e SPIFFS remotamente sem cabo USB
- **Dual OTA Partitions**: Sistema ping-pong com 2x 1.5MB partições (factory + ota_0)
- **Web UI OTA**: Interface integrada no tab Sistema para upload de binários
  - Upload de firmware (.bin) com barra de progresso
  - Upload de SPIFFS (.bin) com barra de progresso
  - Validação de ficheiros e tratamento de erros
  - Auto-reinício após upload bem-sucedido
- **OTA via HTTP API**: Endpoints `/update` e `/update-spiffs` para integração
- **Traduções OTA**: Suporte multi-idioma (PT, EN, ES, FR, DE, IT)

#### Alterações Técnicas
- **Partição Nova**: `partitions_ota.csv` substitui `huge_app.csv`
  - factory (app0): 0x10000 - 1.5 MB (partição ativa)
  - ota_0 (app1): 0x190000 - 1.5 MB (partição backup)
  - SPIFFS: 0x310000 - 896 KB (reduzido de 1 MB)
  - NVS: 0x9000 - 24 KB (preservado)
- **Firmware Size**: 1.24 MB (78% de 1.5 MB limite)
- **SPIFFS Size**: ~70 KB após compressão (suficiente para 896 KB)

#### Documentação
- **OTA_GUIDE.md**: Guia completo de uso OTA (400+ linhas)
- **README.md**: Atualizado com instruções OTA
- **flash.bat**: Atualizado com informação de partições OTA

#### Segurança
- Rollback automático em caso de falha OTA
- Validação de binários antes de aplicar
- Preservação de configuração (NVS) durante OTA

### Correções
- Nenhuma (versão focada em OTA)

### Breaking Changes
- **Partições**: Dispositivos com v1.2.0 ou anterior devem fazer flash completo via USB
- **SPIFFS**: Reduzido para 896 KB (ainda suficiente após compressão)

### Ficheiros da Release
```
v1.3.0-pro-ota/
├── flash.bat           ← Flash completo (primeira vez)
├── erase.bat           ← Apagar flash
├── esptool.exe         ← Ferramenta de flash (6.3 MB)
├── bootloader.bin      ← Bootloader ESP32 (17 KB)
├── partitions.bin      ← Partições OTA (3 KB)
├── boot_app0.bin       ← Boot app selector (8 KB)
├── firmware_pro.bin    ← Firmware v1.3.0 (1.24 MB)
├── spiffs.bin          ← Interface Web (896 KB)
├── firstboot.flag      ← Flag de primeira inicialização
├── README.md           ← Instruções completas
└── CHANGELOG.md        ← Este ficheiro
```

### Estatísticas de Build
- **Firmware Size**: 1,246,352 bytes (1.24 MB)
- **SPIFFS Size**: 917,504 bytes (896 KB)
- **RAM Usage**: 80,548 bytes (24.6% de 327,680 bytes)
- **Flash Usage**: 78.8% de 1.5 MB partition
- **Compilation Time**: ~120 segundos

### Como Atualizar

#### Desde v1.2.0 ou anterior (USB obrigatório):
```batch
flash.bat COM4
```

#### Desde v1.3.0-ota (OTA via Web UI):
1. Aceda ao tab **Sistema**
2. Secção **"Atualizações OTA"**
3. Escolha `firmware_pro.bin` e/ou `spiffs.bin`
4. Clique em **"Enviar"**
5. Aguarde 30-60 segundos

---

## [1.2.0] - 2026-04-15

### Novas Funcionalidades
- Modbus Scanner com auto-discovery de registos
- Perfis Universais JSON para inversores
- Proteção de Fase (Shelly 3EM)
- 4 Agendamentos com janelas de temperatura
- Tarifários Bi-Horário e Tri-Horário

### Melhorias
- Interface Web redesenhada
- Suporte para 6 idiomas (PT, EN, ES, FR, DE, IT)
- MQTT completo (Home Assistant autodiscovery)

### Partições
- `huge_app.csv`: 3 MB app, 1 MB SPIFFS, **SEM OTA**

---

## [1.1.3] - 2026-03-28

### Correções
- Correção de bugs em PWM multi-canal
- Melhorias de estabilidade WiFi

---

## [1.1.2] - 2026-03-15

### Novas Funcionalidades
- 4 Canais PWM independentes
- Desfasamento automático entre canais

---

## [1.1.1] - 2026-02-20

### Melhorias
- Otimização de memória
- Correções de interface web

---

## [1.0.3] - 2026-01-10

### Release Inicial PRO
- 4 sondas DS18B20
- PWM até 100%
- Ativação por chave (Chip ID)
- Interface Web PRO

---

## Formato do Changelog

Este changelog segue o formato [Keep a Changelog](https://keepachangelog.com/pt-BR/1.0.0/),
e este projeto adere ao [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

### Tipos de Mudanças
- **Added**: Novas funcionalidades
- **Changed**: Alterações em funcionalidades existentes
- **Deprecated**: Funcionalidades que serão removidas
- **Removed**: Funcionalidades removidas
- **Fixed**: Correções de bugs
- **Security**: Correções de segurança

### Versionamento Semântico
- **MAJOR** (1.x.x): Mudanças incompatíveis (breaking changes)
- **MINOR** (x.1.x): Novas funcionalidades compatíveis
- **PATCH** (x.x.1): Correções de bugs compatíveis

---

**Copyright © 2026 Sérgio da Silva - AlternativaIOT**
