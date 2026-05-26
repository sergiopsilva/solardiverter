# Changelog - SolarDiverter PRO v1.3.2

## [1.3.2] - 2026-05-07 (build 4)

### Correções (build 4)
- **Controlo AUTO — instabilidade com Shelly 3EM / fontes lentas (bug crítico)**:
  - Removido bypass `stale_adjust_cooldown` que disparava o P-term múltiplas vezes em dados stale (a cada 500ms antes de `slow_source` activar). Com Shelly 3EM (polling 3s) este bypass provocava 3-4 ajustes de P antes de qualquer feedback real, causando overshoot e oscilação continuada.
  - I-term pausado entre leituras para slow sources: o integrador acumulava 30 ciclos (3s) antes de qualquer feedback, resultando em windup. Agora o I-term só acumula/aplica no ciclo com dados novos.
  - Comportamento esperado pós-fix: duty ajusta no máximo 1x por polling do Shelly (3s), oscilação eliminada.
- **UI — Diverter box**: label mostra agora `X% · Y W` em vez de apenas `Y W`

## [1.3.2] - 2026-05-07 (build 3)

### Correções (build 3)
- **SolarEdge (SunSpec)**: driver completamente reescrito com suporte a scale factors
  - Registo PV: 40084 (S16) + SF 40085 (S16)
  - Registo rede: 40206 (S16) + SF 40207 (S16)
  - `applyScaleFactor(raw, sf)` → `raw × 10^sf` (padrão SunSpec correto)
  - Sentinel NaN: 0x8000 em raw ou SF retorna 0.0
- **Huawei SUN2000**: registos corrigidos com base em validação FreeDS
  - PV: 32080 → 32064 ("Total Input Power", compatível com todos os modelos)
  - SOC bateria: 37004 (U16, %)
  - Potência bateria: 37001 (S32, W; positivo = carga)
  - `has_soc` agora `true`
- **SMA Sunny Boy/Tripower (Modbus TCP)**: leitura de potência PV adicionada
  - Registo 30775 = "Total DC input power" (validado FreeDS)

## [1.3.2] - 2026-05-07 (build 2)

### Correções (build 2)
- **Filtro de sentinels SunSpec/Modbus NaN** em todos os inversores TCP:
  - `modbus_tcp_generic.h` (base) — `0xFFFF`, `0x8000`, `0x80000000` → valor zero
  - `modbus_universal_source.cpp` (JSON) — INT16/UINT16/INT32/UINT32/FLOAT32 NaN
  - `foxess_modbus_tcp.h` — lambdas `readS16`/`readU16` com guard NaN
  - `goodwe_modbus_tcp.h` — leituras inline com guard NaN
  - `growatt_modbus_tcp.h` — `parseU32/S32/U16` com guard NaN
  - `solax_modbus_tcp.h` — lambdas bloco 1 e bloco 2 com guard NaN
  - `sigenergy_modbus_tcp.cpp` — `parseRegisters()` com guard NaN
  - `solis_modbus_tcp.cpp` — `parseU32/S32/U16` com guard NaN
  - Huawei e SolarEdge herdam automaticamente via `ModbusTcpGenericSource`
- **UI — Margem de Fase**: valor `99999W` (proteção desativada) exibido como `N/A`
- **UI — Desequilíbrio de Fases**: cálculo corrigido (média aritmética com sinal, não soma de absolutos)
- **UI — Total de Fases**: novo campo `Total (L1+L2+L3)` na grelha de potências por fase
- **i18n**: chave `phase_total` adicionada em 6 idiomas (PT/EN/ES/FR/DE/IT)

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

### Estatísticas de Build (build 2 — 2026-05-07)
- **Firmware Size**: 1,249,632 bytes (~1.19 MB) — Flash ~79.4% de 1.5 MB
- **SPIFFS Size**: 917,504 bytes (896 KB)
- **Checksums**:
  - `firmware_pro.bin`: `B7370119125584F6...`
  - `spiffs.bin`: `35D790A7566366CC...`

### Ficheiros da Release
```
v1.3.2-pro/
├── flash.bat           ← Flash completo (primeira vez)
├── erase.bat           ← Apagar flash
├── esptool.exe         ← Ferramenta de flash (6.3 MB)
├── bootloader.bin      ← Bootloader ESP32 (17 KB)
├── partitions.bin      ← Partições OTA (3 KB)
├── boot_app0.bin       ← Boot app selector (8 KB)
├── firmware_pro.bin    ← Firmware v1.3.2 (1.18 MB)
├── spiffs.bin          ← Interface Web (896 KB)
├── firstboot.flag      ← Flag de primeira inicialização
├── README.md           ← Instruções completas
└── CHANGELOG.md        ← Este ficheiro
```

### Como Atualizar

#### Desde v1.3.0-OTA ou superior (OTA via Web UI):
1. Aceda ao tab **Sistema**
2. Secção **"Atualizações OTA"**
3. Escolha `firmware_pro.bin` e clique em **"Enviar"**
4. Aguarde 30-60 segundos
5. (Opcional) Envie também `spiffs.bin` se precisar atualizar a interface

#### Desde v1.2.0 ou anterior (USB obrigatório):
```batch
flash.bat COM4
```

---

**Copyright © 2026 Sérgio da Silva - AlternativaIOT**
