# Changelog - SolarDiverter PRO v1.3.3

## [1.3.3] - 2026-05-15 (build 18)

### Melhorias (build 18)
- **WiFi Setup — IP atribuído exibido imediatamente**: durante a configuração inicial, o dispositivo testa a ligação WiFi antes de reiniciar (mantendo o AP activo por até 20s). Se a ligação for bem-sucedida, o IP obtido é exibido em destaque na página de confirmação e uma aba com esse IP é aberta automaticamente no browser. Elimina a necessidade de consultar o router ou usar mDNS para descobrir o IP após configuração.

## [1.3.3] - 2026-05-12 (build 16)

### Novidades (build 16)
- **DuckDNS — actualizador de IP dinâmico integrado no firmware**: o ESP32 actualiza automaticamente o registo DuckDNS com o IP público do router, permitindo acesso remoto via nome fixo (ex: `http://diverter.duckdns.org:8080`). Configuração na aba **Rede**: subdomínio, token e intervalo de actualização (1–60 min). A primeira actualização é feita imediatamente ao arrancar quando activado. A configuração é persistida em SPIFFS.

## [1.3.3] - 2026-05-12 (build 15)

### Correções (build 15)
- **MQTT — slider de boost causava entidades momentaneamente indisponíveis**: ao mover o slider `boost_duration` no HA, o PubSubClient desligava e o broker publicava o LWT "offline" — todas as entidades ficavam unavailable durante ~1-2s e era necessário repetir a operação. Causa raiz: PubSubClient usa um único buffer de 1024 bytes partilhado entre RX e TX; ao publicar o estado de resposta imediatamente após receber o comando (no mesmo `mqtt_client_.loop()`), havia colisão RX/TX → overflow de buffer → desconexão. Corrigido com: buffer 1024 → 2048 bytes (`setBufferSize(2048)`) e delay de 100ms entre recepção de comando e publicação do estado de resposta (`pending_publish_after_ms_`).

## [1.3.3] - 2026-05-12 (build 14)

### Correções (build 14)
- **BOOST via HA não funcionava**: o handler MQTT de `mode` cancelava o boost em qualquer comando recebido, incluindo quando a entidade SELECT do HA re-confirmava o modo actual (ex: enviava `mode=AUTO` estando já em AUTO após activar boost). Corrigido: o boost só é cancelado quando `new_mode != g_config.pwm.mode` (mudança real de modo).
- **BOOST — expiração do temporizador não respeitava modo por canal**: ao expirar, o firmware repunha sempre `LoadMode::AUTO` em todos os canais independentemente do modo anterior. Corrigido: cada canal volta ao seu `ch_boost_prev_mode[i]` guardado antes do início do boost.
- **BOOST — canal 0 sobrescrito durante boost activo**: o espelho de configuração do Canal 1 sobrepunha-se ao modo BOOST durante boost activo. Corrigido com guarda `!g_system_state.boost_active`.

## [1.3.3] - 2026-05-12 (build 13)

### Melhorias (build 13)
- **OLED — ecrã BOOST activo**: quando o modo BOOST está activo, o display muda automaticamente para um ecrã dedicado (`⚡ BOOST ACTIVO`) com duty% em fonte grande, barra de progresso e tempo restante (`Resto: Xm Xs` / `Resto: Xh Ym`). Ao terminar o boost, o display regressa ao ecrã ENERGY automaticamente.
- **MQTT — throttle de publicação de estado 5s → 2s**: o intervalo mínimo entre publicações periódicas de estado foi reduzido de 5000ms para 2000ms, melhorando a responsividade no HA.

## [1.3.3] - 2026-05-12 (build 12)

### Correções (build 12)
- **MQTT — publicação de estado imediata após comando** (`pending_state_publish_`): antes, o HA enviava um comando e esperava até 5s pelo estado confirmado, assumia falha e reenviwava. Agora, após qualquer comando recebido (`mode`, `boost`, `manual_duty`, etc.), o estado é publicado no mesmo ciclo do loop (< 100ms) — o HA confirma instantaneamente.
- **MQTT — publicação de estado imediata após reconexão**: ao reconectar, o HA ficava sem estado actualizado até ao próximo ciclo de 5s, mostrando entidades como "unavailable" ou desactualizadas. Corrigido: `pending_state_publish_ = true` é definido logo após a ligação bem-sucedida.
- **Boot protection — apenas bloqueia `mode=OFF`**: antes, todos os comandos `mode` eram bloqueados durante 30s após boot, impedindo pôr AUTO/MANUAL via HA logo após arranque. Agora só o comando `OFF` é bloqueado (evita que a mensagem retida "OFF" do HA sobrescreva o modo no arranque); `AUTO` e `MANUAL` passam imediatamente.

## [1.3.3] - 2026-05-11 (build 11)

### Melhorias (build 11)
- **Cascade — 2º passe de redistribuição de potência**: quando o último canal activo satura a 100% e ainda existe potência sobrante (`remaining_w > 0`), esse excesso é redistribuído de volta aos canais já activos (`ch_engaged=true`), em ordem de activação (Canal 1 primeiro). Exemplo com 4 canais × 2000W e alvo 5000W: 1º passe entrega 400W+800W+1000W+2000W=4200W; 2º passe sobe Canal 1 de 20% para 60% (mais 800W), totalizando 5000W absorvidos. Segurança nuvem: quando a potência disponível cai, `ch_engaged` fica `false` no 1º passe — o 2º passe ignora automaticamente esse canal sem lógica adicional.

## [1.3.3] - 2026-05-11 (build 10)

### Correções (build 10)
- **Cascade — `cascade_enabled` sempre false**: a UI PRO nunca envia a chave `pwm_cascade_enabled` (apenas `pwm_phase_shift`), pelo que o firmware entrava sempre no ramo legado (apenas Canal 1 recebia duty). Corrigido com auto-detecção: cascade é activado automaticamente quando existem 2 ou mais canais AUTO activos, independentemente do flag de configuração.
- **Cascade — `auto_start_pct` bloqueado pelo `eff_spill_frac`**: o limiar de arranque do Canal 3 (`auto_start_pct=40%`) era comparado com `per_ch_duty[ref]` que está limitado ao spillover threshold (20%) — a condição nunca era satisfeita, mantendo Canal 3 permanentemente inactivo. Corrigido com `virtual_ch_pct[ref] = target_power_w / rated_load_w × 100%`, não afectado pelo capping do spillover.

## [1.3.3] - 2026-05-11 (build 9)

### Correções (build 9)
- **Cascade — deadlock com `spillover_on_pct = 0`**: quando o threshold de spillover não estava configurado (valor 0), `spill_power = 0W` tornava `spillover_active = true` para qualquer potência, fazendo Canal 1 receber sempre 0W e Canal 2 nunca ser avaliado. Corrigido com pré-computação de `eff_spill_frac` (fallback 20% se 0), limitado ao mínimo com o `auto_start_pct` do canal seguinte para evitar antecipação prematura.

## [1.3.3] - 2026-05-11 (build 8)

### Correções (build 8)
- **PWM — apenas Canal 1 produzia sinal**: o método legado `init(float frequency)` em `pwm_driver.h` só chamava `initChannel(0, frequency)` — apenas o GPIO25 (Canal 1) era configurado no LEDC (`ledcSetup` + `ledcAttachPin`). Os GPIOs 26 (Canal 2), 33 (Canal 3) e 5 (Canal 4) nunca eram inicializados, resultando em ausência total de saída PWM nos canais 2, 3 e 4. Corrigido para inicializar todos os 4 canais.

## [1.3.3] - 2026-05-10 (build 7)

### Correções (build 7)
- **BOOST — não funciona com canal em modo OFF**: o override de modo OFF no `applyDutyAll()` forçava o duty a 0 mesmo durante boost global, bloqueando o sinal. Corrigido: o override OFF cede ao boost global (`g_system_state.boost_active`).
- **BOOST — duty armazenado como % em vez de 0-255**: o endpoint `/api/boost` guardava `boost_duty` como percentagem (0-100), mas `applyDutyAll()` interpretava-o como valor PWM bruto (0-255) — 100% resultava em ~39% real. Corrigido para escalar `boost_duty × 255 / 100` na recepção HTTP.
- **BOOST — expiração revertia sempre para AUTO**: ao expirar o temporizador, o firmware repunha sempre `LoadMode::AUTO` em vez do modo anterior. Adicionado `ch_boost_prev_mode[i]` para guardar o modo antes do BOOST e repô-lo na expiração.
- **UI — `rated_load_w` por canal não guardava o valor global**: ao gravar a tab de potência, o campo global `#rated_load` não era propagado para os campos por canal (`channels[i].rated_load_w`), causando discrepância entre o algoritmo de controlo e os valores de display. Corrigido na função `savePowerTab()` do JavaScript.

## [1.3.3] - 2026-05-11 (build 6)

### Correções (build 6)
- **Sensores — sobrevivem a atualização de SPIFFS**: os IDs de sensores (água, triac, ambiente, extras 1–5) são agora guardados em NVS além de SPIFFS. Antes, um reflash do SPIFFS apagava o `config.json` e todos os sensores eram perdidos; o NVS apenas recuperava WiFi/MQTT/PWM. Com esta correção, os sensores persistem mesmo que o SPIFFS seja atualizado.

## [1.3.3] - 2026-05-11 (build 5)

### Correções (build 5)
- **Modo MANUAL→AUTO — descida lenta do PWM**: ao mudar de MANUAL para AUTO, o algoritmo PI descia apenas 1-3 passos por ciclo (100ms), demorando até 20-30 segundos a convergir. Novo bloco "Rapid Descent" desce 20 passos/ciclo (~0.9s de 70%→0%), executa antes do peak shaving para não ser bloqueado.
- **Nome do dispositivo — sufixo ID ausente**: o endpoint `/api/status` enviava apenas o nome base (`SolarDiverter`) sem o sufixo do chip ID (`EB4C`). Corrigido para construir o nome completo em C++.
- **MQTT — entidades numéricas como slider**: discovery MQTT sem campo `mode` → HA exibia caixa de texto. Adicionado `"mode":"slider"` em `publishDiscoveryNumber()`.
- **MQTT — modo MANUAL não ativava PWM**: o handler MQTT de modo apenas atualizava `g_config.pwm.mode` mas não sincronizava `channels[0].mode` nem `channels[0].manual_duty`, causando override a zero. Sincronização idêntica ao handler HTTP adicionada.

## [1.3.3] - 2026-05-11 (build 4)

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
