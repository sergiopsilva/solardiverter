# Changelog — SolarDiverter

## v2.0.0-pro — 12 November 2026 (build 16)

### 🔍 Diagnóstico de auth — identificar quem tenta entrar sem password

- **Pedido (cliente)**: logs "Failed login attempt from 192.168.1.9" sem nenhum aparelho conhecido com esse IP.
- **Adicionado**: cada tentativa de login falhada regista agora o **IP + MAC (via tabela ARP) + User-Agent + URI** do pedido:
  - `Failed login attempt 1/3 from 192.168.1.9 [MAC A4:CF:12:...] UA=Mozilla/5.0 (Android...) URI=/status`
  - O MAC identifica o fabricante do aparelho e o User-Agent o tipo de cliente (browser de telefone, script, app) — fecha a dúvida na próxima rajada.
- Aplicado a PRO e LITE (o LITE passou também a registar o IP, que antes não registava).

---

## v2.0.0-pro — 11 November 2026 (build 15)

### ⚡ FIX — Excedente fantasma com bateria a carregar (PWM preso a 100%)

- **Sintoma (cliente)**: bateria a carregar com o solar + casa a importar da rede → o diverter "via" excedente que não existia e prendia o PWM a 100% — aquecia sem excedente, sem min-temp e sem agendamento ativos (a água passava do min-temp + margem sem parar).
- **Causa**: no cálculo do excedente total (`total_excess = grid_export + battery_charging`), o carregamento da bateria era sempre contado como excedente disponível — mesmo quando a rede estava a **importar** (sinal de que o solar está todo a ser usado pela casa + bateria). Nesse cenário, desviar o carregamento da bateria aumenta diretamente a importação da rede.
- **Correção**: quando a rede está a importar (> 20 W, margem para ruído de medição), o excedente é forçado a **0** — sem excedente, o AUTO não aquece. O desvio do carregamento da bateria continua a funcionar nos casos corretos: rede a exportar ou em equilíbrio (~0 W).
- Aplicado a PRO e LITE. O min-temp (temperatura mínima) nunca esteve errado — era o AUTO com o excedente fantasma que continuava a aquecer depois de o min-temp libertar.

---

## v2.0.0-pro — 11 November 2026 (build 14) — MQTT robusto + UI estado + backup config OTA

### 🔧 FIX — Comandos MQTT lentos/perdidos, "manual não sai do auto", entidades indisponíveis

- **Sintomas (cliente)**: selecionar MANUAL no HA não tirava o diverter de AUTO; resposta lenta; instabilidade; entidades "indisponíveis" por vezes.
- **Causa raiz**: todo o MQTT corria no **loop principal** com os timeouts default do PubSubClient (15 s). Um broker inacessível ou uma ligação TCP "morta" bloqueava o loop **15–30 s por tentativa** — durante os bloqueios, comandos do HA perdiam-se (a ligação parecia viva mas estava morta), a UI web pendurava e a acumulação de bloqueios podia disparar o watchdog de 60 s → reboot → LWT "offline" → entidades indisponíveis.
- **Correções**:
  1. **Task MQTT dedicada** (core 0, 8 KB): ligação/reconexão, processamento de comandos e publicação de estado (throttle 2 s) saem do loop principal. O loop apenas lê o estado da ligação — sensores, controlo de carga e HTTP nunca mais são bloqueados pelo MQTT.
  2. **Timeouts curtos** (`setSocketTimeout(3)` + `WiFiClient::setTimeout(3)`): connect/CONNACK/leituras limitadas a ~3 s; ligações mortas são detetadas em segundos (antes: até 30 s) — comandos perdidos e "ficar online mas surdo" praticamente eliminados.
  3. **Boot sem bloqueio**: `connect()` deixou de ser chamado no arranque (podia atrasar o boot 15–30 s); a task liga em background.
  4. **Config MQTT dinâmica**: a task deteta mudanças de broker/porta/credenciais/enable via hash e re-inicializa em segurança (sem races — só a task toca no cliente MQTT). O endpoint de gravação de config web também deixou de bloquear.
  5. **Comandos nunca escrevem flash**: `mode`/`manual_duty`/`max_duty`/`boost_*` passam a marcar a config "dirty" (o loop grava no ciclo seguinte, `config_dirty_time=0` = gravar JÁ) — mantém a persistência imediata do Boost da build 13 sem NVS a partir de outra task.
  6. **Logger thread-safe** (mutex) — logs de duas tasks sem linhas entrelaçadas.
  7. **Fonte de energia MQTT** (`MqttEnergySource`) com os mesmos timeouts curtos.
- Publicação de estado ~100 ms após cada comando (delay RX/TX) para o HA confirmar a mudança de modo de imediato.
- Mesmas correções aplicadas ao firmware LITE.

### ✨ UI — Estado do Sistema com leituras da fonte de dados (pedido do cliente)

- No bloco **Fonte de Dados** aparecem agora as **leituras de potência da fonte principal** (ex.: Shelly EM com duas pinças):
  - `Shelly — Shelly EM (Gen1) (192.168.1.18)`
  - `Rede: 811 W · PV: 45 W` — pinça 1 = rede, pinça 2 = PV
  - Novos campos no `/status`: `source_grid_w` (pinça 1) e `source_pv_w` (pinça 2) — leituras próprias da fonte antes da agregação dos PV secundários.
- As linhas de PV secundário identificam-se como tal: **"☀️ PV1 - secundário"** / **"☀️ PV2 - secundário"** (sem duplicar o IP na linha da fonte).
- Novas chaves i18n (`pv1_label`, `pv2_label`, `data_source_grid`, `data_source_pv`) nos 6 idiomas: pt, en, es, fr, de, it.

### 🛡️ FIX — Update SPIFFS apagava a config do dispositivo

- **Causa**: o update SPIFFS substitui a partição inteira — incluindo `/config.json` (config estendida: PV secundário, Boost, agendamentos, sensores). O NVS só guarda os campos críticos, por isso o dispositivo voltava a uma config antiga após atualizar a UI por OTA.
- **Correção**: antes de gravar a partição, o firmware guarda `/config.json` em RAM; no fim do update remonta o SPIFFS e repõe o ficheiro — a config completa sobrevive a atualizações da UI. Aplicado a PRO e LITE.

---

## v2.0.0-pro — 10 November 2026 (build 13)

### ⚡ FIX — Boost continuava a não memorizar com reboot/corte de energia rápido

- **Sintoma (cliente, na build 12)**: mudar a potência/duração do Boost e reiniciar (ou corte de energia) pouco depois fazia os valores voltarem ao estado anterior (80%/60min na primeira utilização).
- **Causa**: MQTT (`boost_power`, `boost_duration`, `boost` ativação) e HTTP `/api/boost` só marcavam a config como "dirty" — a gravação real acontecia **30 s depois** no loop principal. Qualquer reboot/corte de energia antes disso descartava as alterações.
- **Correção**: esses caminhos agora chamam `ConfigManager::save()` **imediatamente** (o rate-limit interno de 2 s continua a proteger a flash). O save diferido de 30 s mantém-se para os restantes caminhos.
- Testado no dispositivo: mudar valores via `/api/boost` + reboot imediato → valores mantêm-se após o boot.

---

## v2.0.0-pro — 10 November 2026 (build 12)

### ⚡ FIX — potência do Boost voltava sempre a 80% após reboot

- **Sintoma**: a potência do Boost definida pelo utilizador (slider do painel Boost na UI ou entidade `boost_power` no HA) era ignorada após um reboot — o valor voltava sempre ao default de **80%**.
- **Causa**: `boost_duty_pct` vivia só em RAM (`system_state.h`, default fixo 80) e **nunca era restaurado do config no boot**; os caminhos que o alteravam (MQTT `boost_power`, `/api/boost`, sliders da UI) não o persistiam.
- **Correção**:
  - Novos campos globais persistidos no `config.json`: `boost_duty_pct` (default 80) e `boost_duration_min` (default 60) — carregados no boot para o estado global.
  - Persistência (config_dirty → save) quando o valor muda: MQTT `boost_power`, `boost_duration`, `boost` (ativação), HTTP `/api/boost` e POST `/config` (novos campos aceites).
  - UI: os sliders do painel Boost agora gravam o valor ao mudar (`onchange` → POST `/config`), sem precisar de ativar o Boost.
- Configs antigas mantêm-se — os defaults aplicam-se na primeira leitura.

---

## v2.0.0-pro — 9 November 2026 (build 11)

### 🔐 Lockout de auth POR IP + logging do IP nas falhas

- **Problema (cliente)**: logs cheios de "too many failed attempts" — a proteção brute-force era **global**: qualquer cliente sem credenciais (bots da internet, browser sem cache, scripts) bloqueava o dispositivo durante 25 s para TODOS, incluindo o dono com credenciais válidas.
- **Correção**: contadores de falha e lockout passam a ser **por IP** (até 4 IPs rastreados, evicção do mais antigo):
  - Um IP sem credenciais bloqueia-se a si próprio; os restantes continuam a funcionar.
  - Cada falha é registada nos logs com o **IP de origem** (`Failed login attempt 1/3 from 192.168.1.x`), permitindo identificar o culpado.
  - Mensagens 429 específicas por IP.
- Comportamento mantido: 3 falhas em 5 min → lockout 25 s; atraso de 2 s por falha; login válido limpa o contador do IP.
- SECURITY.md atualizado.

---

### 🌡️ Min-Temp sobrepõe-se às proteções de bateria (opção, default ON)

- **Problema (cliente)**: com híbrido (Solax) + bateria, a "temperatura mínima de segurança" mostrava o aviso "ACTIVA" mas o canal ficava a 0 W — a **proteção de bateria** (SOC < `min_battery_soc`, default 80%) e a **prioridade de bateria** (descarga) devolviam antes de aplicar o floor do min-temp. No inverno (SOC baixo) a segurança nunca aquecia.
- **Nova opção** `min_temp_override_all` (**default ON**), checkbox na secção de temperatura mínima: quando ativa e a água está abaixo do mínimo, o min-temp sobrepõe-se a:
  - Proteção de bateria (SOC mínimo) e prioridade de bateria (descarga) — pode gastar bateria para garantir água quente (a proteção de bateria pode ser configurada no próprio inversor);
  - Agendamentos (o duty do schedule passa a ter o floor do min-temp como mínimo).
- **Invariantes mantidos (sempre acima)**: peak shaving (potência contratada — log novo "Peak Shaving sobrepõe-se ao MinTemp"), corte térmico do TRIAC e data timeout.
- **FIX — aviso honesto**: a flag `min_temp_safety_active` é agora limpa nos early-returns (BOOST, OFF, data timeout, corte térmico) — o alerta "SEGURANÇA ACTIVA" nunca mais fica preso a mostrar com PWM 0.
- Config: campo novo em `/config` (GET/POST), `config.json` e NVS (`min_temp_ovr`); i18n em 6 línguas.

---

### ☁️ Nova fonte: GoodWe SEMS Portal Cloud (`goodwe_sems`)

- **Problema**: inversores GoodWe antigos (série DNS/DT, ex: GW3000-DNS) **não suportam Modbus TCP** — o módulo WiFi "Solar-WiFi" apenas envia dados para a nuvem SEMS Portal (sem API local). A fonte `goodwe_tcp` nunca ligava (porta 502 recusada).
- **Solução**: nova fonte `GoodweSemsHttpSource` que lê a **nuvem SEMS Portal** (a mesma API da app oficial):
  - Login na API v3 (`www.semsportal.com/api/v3/Common/CrossLogin`) com fallback automático para o login SEMS+ (`semsplus.goodwe.com`, password = base64(md5)).
  - Leitura de `PowerStation/GetMonitorDetailByPowerstationId` → campos `ppv` e `pgrid` do campo `d` do inversor.
  - Re-login automático quando o token expira (códigos 100002/C0602); backoff de 5 min após 3 falhas; poll a cada 30 s.
  - `pgrid` SEMS (+ exporta) convertido para a convenção do SolarDiverter (+ importa).
  - **Segurança**: deteção de dados obsoletos na nuvem (`lastUpdateTime` > 15 min) — se o inversor deixar de enviar para a nuvem, a fonte falha e o DATA TIMEOUT do sistema força **PWM = 0** em modo AUTO (mesma proteção já existente para outras fontes).
- **UI**: novo modelo "SEMS Portal Cloud (qualquer série)" na marca GoodWe (Meters tab) — campos conta/palavra-passe SEMS + **ID da central** (powerStationId). Campo IP e porta escondidos para este tipo.
- **Limitação**: o inversor envia para a nuvem a cada ~3–5 min, por isso os valores têm essa idade máxima (delay inerente ao cloud; para dados locais em tempo real é preciso EzLogger Pro).
- Config: `source.sems_plant_id` novo campo no `/config` (GET/POST).

---

### 🎚️ FIX — sliders do Boost eram pisados pelo polling de estado

- **Sintoma**: ao arrastar os sliders do Boost (nível % e duração), os valores "saltavam" de volta para o valor anterior 1–2 s depois — parecia que o slider "não assumia".
- **Causa**: o `updateStatus()` (polling de ~2 s) sincronizava sempre os sliders com `boost_duty_pct`/`boost_duration_min` do dispositivo (guard apenas para o slider em foco). O valor do utilizador era sobrescrito no poll seguinte, antes de carregar em "Activar".
- **FIX (só FS/UI)**: a sincronização só acontece quando o valor do dispositivo **muda de facto** (tracking de `lastSyncedBoostDuty`/`lastSyncedBoostDuration`) — o utilizador pode arrastar os sliders à vontade; ao ativar, o dispositivo publica os valores novos e a UI sincroniza.
- Firmware recompilado com BUILD_NUMBER 8 (código idêntico ao build 7); SPIFFS regenerado.
- QA completo executado no build 7 (192.168.1.140): modos OFF/AUTO/MANUAL persistem entre reinícios; Boost ativa/cancela corretamente (duty 60% → PWM 153); canais PWM seguem o duty em todas as transições; CSRF/segredos/JSON de UI OK.

---

## v2.0.0-pro — 13 October 2026 (build 7)

### 📡 Deye / Sunsynk e Sofar via logger Solarman — protocolo V5 (leituras a funcionar)

- **Problema**: os presets Deye/Sunsynk (e Sofar LSW-3) ligavam ao logger Solarman na porta 8899 com **Modbus TCP puro** — a ligação TCP era aceite ("consigo ligar") mas os pedidos nunca tinham resposta ("sem leituras"), porque o logger só fala o protocolo proprietário **Solarman V5** (frames `A5 … 15` com checksum, sequência, SN do logger e Modbus RTU+CRC encapsulados). A app Solarman funcionava porque implementa o V5.
- **Correção**: `ModbusTcpGenericSource` (PRO) ganhou transporte **Solarman V5** (`use_solarman_v5` + `logger_sn` na config da fonte):
  - Frame V5 de pedido: `A5 | len | 0x4510 | seq | SN logger | payload | checksum | 15` com o pedido Modbus RTU (FC03/04 + CRC16) encapsulado.
  - Resposta `0x1510` validada (checksum, sequência, SN) — tolera keep-alives (`0x4710`) e o CRC RTU duplicado de alguns loggers.
  - **Modbus ID = 1** (endereço do inversor no barramento RS-485 do logger); o **SN é o do LOGGER** (campo novo na UI), não o do inversor.
- **UI**: nova secção "Logger Solarman (protocolo V5)" com checkbox e campo SN — aparece automaticamente nos perfis com `transport: solarman_v5` (Deye/Sunsynk 1F/3F/string e Sofar HYD/KTLX).
- Mapa de registos confirmado para o **SUN-6K-SG05LP1-EU-AM2-P** (protocolo 0x0201) contra o documento oficial Deye V1.19 e o repo `VMrenato/homeassistant-deye-tcan485-esphome` (hardware real): grid 169, PV1 186, SOC 184, bateria 190, carga 178 — igual ao preset existente; o problema era só o transporte.
- Obtém o SN do logger na app Solarman (informação do dispositivo) ou na página web do logger (admin/admin). Nota: o logger aceita **1 cliente** de cada vez — se a app Solarman estiver aberta no telemóvel, a ligação do SolarDiverter pode ser retomada automaticamente ao fechar a app.

---

## v2.0.0-pro — 3 October 2026 (build 6)

### 🔓 Bootstrap OTA — atualização remota de UIs antigas (pré-v2.0)

- **Problema**: dispositivo com UI antiga (pré-v2.0, sem header CSRF) e firmware novo ficava bloqueado para atualizações remotas — `/update` e `/update-spiffs` eram rejeitados com "Security header missing" e, sem USB no local, não havia forma de atualizar o SPIFFS via DNS.
- **Exceção aplicada** (só firmware): `/update` e `/update-spiffs` isentos do header CSRF (upload de ficheiro não é forjável cross-site); com auth desativada o upload é permitido (pré-v2.0), com auth ativa as credenciais Basic continuam obrigatórias.
- **Fluxo suportado**: v1.3.6 remoto → firmware build 6 pela UI antiga → após reboot, `spiffs.bin` pela UI antiga → UI nova instalada e tudo normalizado.
- Rate-limit e guard multipart mantidos. Ver SECURITY.md.

---

## v2.0.0-pro — 3 October 2026 (build 5)

### 🌐 FIX — página OTA dedicada (ota.html)

- **`ota.html` não enviava o header CSRF `X-SolarDiverter: 1`** — o firmware v2.0+ rejeitava o POST com "Security header missing" e era impossível atualizar firmware/SPIFFS pela página OTA dedicada (a UI principal nunca teve o problema — o `script.js` já envia o header em todos os POSTs).
- Corrigido no `ota.html` (upload de firmware e SPIFFS) + SPIFFS regenerado (`spiffs.bin` MD5 `020c5dc0...`).
- Firmware recompilado com BUILD_NUMBER 5 (código idêntico ao build 4).
- Para atualizar um dispositivo com o SPIFFS antigo: usar a **UI principal** (Sistema → Firmware, que já envia o header) ou USB.

---

## v2.0.0-pro — 1 October 2026 (build 4)

### ⚡ BUG corrigido — canal ficava preso após Boost (não voltava ao AUTO)

- **Sintoma reportado por cliente**: após ativar o Boost, o desviador não voltava a assumir o modo AUTO — o seletor global mostrava AUTO mas o dispositivo não aquecia; só voltava a funcionar depois de clicar na opção AUTO.
- **Causa**: durante o boost, os modos dos canais passam a BOOST. Se a config era gravada nesse intervalo (ex.: comando MQTT do HA, ou save na UI), o flash ficava com os canais em BOOST. Num reboot o estado RAM (prev-mode) perdia-se: o canal arrancava em BOOST e, ao expirar o timer, revertia para OFF (default) — o seletor global continuava em AUTO mas o canal ficava OFF.
- **Correções**:
  - **Cura no boot**: canal em BOOST após reboot reverte para o modo global (CH1) / AUTO (restantes) e persiste (`config_dirty`).
  - **Restauros persistem**: expiração e cancelamento de boost (HTTP `/api/boost`, MQTT ON/OFF, formato legacy) restauram os modos por canal **e** gravam-nos no flash.
  - **Boost a 0%** é ignorado/cancelado em vez de bloquear o AUTO durante toda a duração (HTTP trata `duty<=0` como cancel; MQTT ON ignora `boost_power=0`; `load_control` só entra no ramo boost com `boost_active && boost_duty>0`).
  - **Cancelamento legacy MQTT** (`boost`="0") passou a restaurar os modos por canal (antes só restaurava o modo global).
- Apenas firmware (PRO) — sem alterações na WebUI/JS. Atualização OTA preserva a config; reiniciar após o update para a cura de boot atuar.

---

## v2.0.0-pro — 28 September 2026 (build 3)

### 🕐 BUG corrigido — hora "desconfigurava" ~24h após o boot

- **Causa**: o re-sync NTP a cada 24h usava `configTime(0, 0, server)`, que no core arduino-esp32 3.x repõe internamente o timezone para UTC (via `setTimeZone()`). Como o TZ configurado não era reaplicado, o relógio saltava para UTC cerca de 24h após o arranque — a Web UI passava a mostrar uma hora que não tinha sido configurada.
- **Correção**: NTP passa a ser iniciado/re-sincronizado com `configTzTime()` (SNTP + TZ numa só chamada, sem reset para UTC). No re-sync de 24h usa-se `g_config.timezone` (a cópia `config_` do boot ficava desatualizada se o fuso fosse alterado pela UI depois do arranque).
- Aplicado em PRO e LITE (`system_core.cpp`).
- **Nota**: as etiquetas de hora dos gráficos de histórico são renderizadas no fuso horário do browser; se o PC do cliente estiver noutro fuso, podem diferir do relógio do dispositivo (comportamento conhecido, não alterado).

---

## v2.0.0-pro — 10 September 2026 (build 2)

### ⏱️ Schedule + Tmax + excedente solar

- **Excedente aproveitado dentro do horário**: com a opção "Libertar canal para AUTO quando T ≥ máx" (`use_auto_on_tmax`) ativa, ao atingir `temp_max` o schedule liberta o canal e o modo AUTO assume imediatamente, usando o excedente solar real durante o resto da janela (antes, no PRO, o AUTO só retomava após o fim do horário).
- **Histerese mantida**: quando a temperatura desce abaixo de `temp_max − 0.5 °C`, o schedule retoma o controlo com o seu PWM configurado.
- **Correção técnica (PRO)**: `update()` só faz early-return do schedule com `schedule_active_ && schedule_heating_`; `processSchedules()` deixou de forçar `current_duty_ = 0` a cada segundo quando liberto para AUTO.
- **Correção técnica (LITE)**: `processSchedules()` deixou de re-zerar o duty a cada segundo quando liberto para AUTO.
- `init()` PRO marca `schedule_heating_ = true` quando arranca com schedule ativo (evita transiente de 1 s no boot).

### 🌐 WebUI — campo use_auto_on_tmax no backend

- **BUG corrigido**: o campo `use_auto_on_tmax` existia na UI mas **não era serializado no GET `/config` nem lido no POST** — ficava sempre `false` no firmware. Agora é persistido corretamente (PRO e LITE).

### 🔆 Perfis Deye/Sunsynk corrigidos e validados

- Validado contra fontes externas: `home_assistant_solarman` (StephanJoubert) e `jlopez77/DeyeInverter`.
- **`deye_sun` (Híbrido 1F)**: + bateria (reg 190) e carga (reg 178); flags `use_32bit_registers=false` e `soc_scale_10=false` aplicados pelo perfil.
- **NOVO `deye_sg04lp3` (Híbrido 3F SUN-8/12K-SG04LP3)**: mapa próprio — grid 625, PV1 672, PV2 673, SOC 588, bateria 590, carga 653.
- **`deye_string` (String G03)**: PV reg 80 (32-bit, escala 0.1), grid reg 82 (validar; zero-export pode exigir contador SDM externo).
- **UI**: perfil passa a aplicar também `scale_factor` (script.js, PRO e LITE).
- **Templates Modbus Universal**: correção "Daily Energy" (60→108) no template 1F; novo `modbus_deye_sg04lp3.json`.

---

## v2.0.0-pro — 6 September 2026 (build 47)

### 🔐 Segurança — hardening IoT (build 47 — 6 September 2026)

- **CSRF**: todos os POSTs exigem header `X-SolarDiverter: 1` (a UI própria envia; páginas cross-site não conseguem) — bloqueia configuração/reinicio/factory-reset via páginas maliciosas na LAN.
- **Rate limiting ativo**: 25 req/s máx. em endpoints autenticados, bloqueio 5s (429). (O código existia mas nunca era chamado — agora é aplicado.)
- **OTA seguro**: `/update` e `/update-spiffs` exigem **Autenticação Web ativa** (password definida) + verificação de **integridade MD5** (`X-MD5` calculado pela UI); POST sem ficheiro deixou de reiniciar o dispositivo (bug corrigido).
- **Validação de credenciais**: password de auth com mínimo de 8 caracteres; impossível ativar auth sem password.
- **Sanitização de input (XSS)**: device_name, nomes de canais PWM/sensores, duckdns subdomain e ntp_server são sanitizados antes de guardar.
- **AP de setup protegido**: `SolarDiverter-Setup` passa a usar WPA2 com password `solardiverter` (documentada no manual/SECURITY.md).
- **`/setup_config` só em modo SETUP**: em modo normal as credenciais WiFi mudam-se apenas via `/config` autenticado.
- **Segredos mascarados nos logs**: o dump de debug do `config.json` no boot imprime passwords como `********`.
- Novo documento **`SECURITY.md`** com o modelo de segurança, limitações e boas práticas.

---

## v1.3.6-pro — 2 September 2026 (build 46)

### Opção de tema no firmware + contraste corrigido (build 46 — 2 September 2026)

- **NOVO — Opção de tema guardada no firmware**: novo campo `ui_theme` na config (persistido em `config.json`, aplicado em qualquer navegador). Selector "Tema da Interface" na aba Sistema (🌙 Escuro / ☀️ Claro) + toggle rápido no header — ambos sincronizados e gravados no dispositivo.
- **Tema claro = aspeto original**: o modo claro volta ao visual original pré-tema (fundo gradiente roxo `#667eea→#764ba2`, cards brancos, botões roxos) — reproduzido fielmente via tokens CSS.
- **FIX — contraste no tema escuro**: ~260 cores hard-coded do tema claro original (caixas `#f5f5f5`/`#e8f5e9`/`#fff3cd`, texto `#666`, badges de estado, tabelas do scanner Modbus, canais PWM, OTA, alertas) convertidas em variáveis CSS com valores por tema. O Modbus Scanner, os canais PWM ("Canal 1" antes do hover) e todos os callouts ficam agora legíveis no escuro.
- **i18n**: chaves de tema adicionadas em PT/EN/ES/FR/DE/IT.

---

## v1.3.6-pro — 1 September 2026 (build 45)

### Fixes (build 45 — 1 September 2026)

- **FIX — dropdown de redes WiFi vazio no primeiro acesso ao AP de setup**: no ESP32 o 1º scan após ligar o AP falha ou vem vazio com frequência (rádio a estabilizar) e não havia retry — o firmware devolvia logo erro/vazio e a página só mostrava as redes ao desligar e voltar a ligar ao AP. Agora: scan pré-iniciado em background ao ligar o AP + até 3 retries automáticos no firmware + até 4 retries no JS da página de setup (clique manual continua disponível como último recurso).
- **FIX — WebUI da bateria AC desatualizada no dispositivo**: o buildfs empacota `pro/data/*.gz` (gerados por `compress_pro.py`), e esses ficheiros não tinham sido regenerados após as alterações em `pro/data_src/`. Regenerados (index.html, script.js, setup.html).
- **NOVO — Tema escuro sóbrio (UI)**: `style.css` reescrito com design system de tokens CSS — paleta estilo OpenGridWorks: fundo quase preto azulado (`#06060c`), painéis slate (`#0a0f1a`), bordas muito subtis (8%) e acento ciano (`#22d3ee`). Cores de estado e fluxos em tons abafados. Toggle claro/escuro no header (🌙/☀️, guardado em `localStorage`; escuro por omissão) e gráficos canvas com cores adaptadas ao tema. Só altera o visual — toda a lógica e funcionalidades mantêm-se.

---

## v1.3.6-pro — 31 August 2026 (build 44)

### Bateria AC — Zendure SolarFlow (build 44 — 31 August 2026)

- **NOVO — Zendure SolarFlow (2400 AC+ / 2400 AC / 2400 Pro / 1600 AC+ / 800)**: bateria AC via API HTTP local (sem cloud) — `GET /properties/report` na porta 80. SOC lido de `electricLevel` (fallback `packData[0].socLevel`); potência calculada `packInputPower − outputPackPower` (+ = carga, − = descarga).
- **UI**: novo tipo "Zendure SolarFlow" no dropdown da bateria AC; os campos Modbus (slave ID, registos) ficam ocultos automaticamente para baterias HTTP; porta muda para 80 por omissão.
- **Requisito**: manter o **HEMS desativado** na app Zendure (senão o smart-matching sobrepõe as consignas manuais).

---

## v1.3.5-pro — 31 August 2026 (build 43)

### Bateria AC — correções Marstek + novas baterias (build 43 — 31 August 2026)

- **FIX — presets Marstek alinhados com o mapa verificado do ViperRNMC**: Venus E v3 → SOC 34002 (÷10) / potência 30001 (int16); Venus E v1/v2 → SOC 32104 (×1) / potência 32102 (int32, 2 registos). Os presets anteriores estavam trocados entre v2/v3 (o "v2" usava o mapa do v3 e vice-versa).
- **FIX — escala do SOC e largura da potência agora configuráveis** na secção avançada da bateria AC: escala ÷10/×1, 16/32-bit, troca de palavras (Little Endian), inversão de sinal e FC3/FC4.
- **NOVO — Marstek Venus A e Venus D** no dropdown da bateria AC (SOC 34002 ÷10 / potência 30001 int16).
- **NOVO — Anker SOLIX Solarbank Max AC / 4 E5000 Pro** via Modbus TCP nativo: SOC reg 10014 (×1, FC4), potência reg 10008 (int32, FC4, sinal invertido). Requer "Third-Party Control" ativo na app Anker; apenas 1 cliente Modbus em simultâneo.
- **Compatibilidade**: configurações antigas mantêm o comportamento anterior (÷10 fixo, int16, FC03) — os novos campos avançados só se aplicam a configurações guardadas com esta versão (`profile_id: ac_battery_v2`). Não é necessário reconfigurar instalações existentes.

---

## v1.3.4-pro — 20 August 2026 (build 42)

### Integração Solplanet / AISWEI (build 42 — 20 August 2026)

- **NOVO — `solplanet_http` (WiFi Dongle / Stick — API local)**: tal como as integrações Shelly, basta inserir o IP do dongle. Auto-detecta porta **8484 (HTTP, firmware antigo)** ⇄ **443 (HTTPS, firmware novo, certificado auto-assinado)**. Lê PV (`pac`), rede (`pac` do contador, +importa/−exporta) e bateria (`soc`/`pb`) em híbridos. Poll de 1 pedido por ~5 s para não bloquear o dongle (ESP32 frágil).
- **NOVO — `solplanet_ailogger_tcp`**: Ai-Logger via Modbus TCP (porta 9999, unit 239, FC04 conforme UM0058). PV = potência total do site (reg 36100, int32); rede = contador SDM630 (reg 36156, **float32 IEEE-754**).
- **NOVO — `solplanet_direct_tcp` / `solplanet_hybrid_tcp`**: RS-485 directo via adaptador TCP (ex: Elfin-EW11). Slave ID por defeito **3** (MB001 ASW GEN). PV reg 1370 (31371, S32 input FC04); rede reg 1111 (41112, S32 holding FC03); híbrido com SOC reg 1621 (31622, escala 0.01) e bateria reg 1618 (31619, S32).
- **FIX — Modbus genérico**: adicionado suporte a function code por registo (FC03/FC04 mistos), leitura float32 IEEE-754 big-endian e divisor de SOC configurável (0.01/0.1/1x).

---

## v1.3.3-pro — 3 June 2026 (build 38)

### Correções — Fontes PV Secundárias (build 38 — 3 June 2026)

- **FIX crítico — PV secundários não apareciam no Energy Flow**: os valores das fontes PV secundárias (PV1/PV2) eram **substituídos** em vez de **somados** ao PV da fonte principal. Agora `solar_production_w += pv_sum` — o PV total reflete sempre fonte principal + todos os leitores PV configurados.
- **FIX — `getPvPower()` retornava 0 para valores negativos em modo PV**: os Shelly reportam exportação/produção como potência negativa (CT orientado para exportação). Todos os sources em `pv_mode` passam a usar `fabsf()` — o sinal é ignorado:
  - `ShellyPmMiniGen3Source` (Shelly PM Mini Gen3 - Fonte PV)
  - `Shelly3EMHttpSource` (Shelly 3EM - Fonte PV)
  - `ShellyProHttpSource` (Shelly Pro 3EM - Fonte PV)
- **FIX — PV secundário com 0 W ao boot sobrescrevia fonte principal**: `ShellyHttpSource` não sobrepunha `getLastUpdateMs()` — o valor padrão retornava `millis()`, tornando a fonte sempre "fresca" mesmo antes do primeiro poll. `solar_production_w` era substituído por 0 durante os primeiros segundos. Corrigido com rastreio explícito de `last_update_ms_` (iniciado a 0; `lu==0` → não fresco).
- **NOVO — `shelly_http_pv`**: novo tipo de fonte para **Shelly EM Gen1 como medidor PV dedicado** — usa o canal 0 (primeiro CT) como produção solar em vez do canal 1. Disponível no dropdown "Modelo / Série" como _"Shelly EM (Gen1) — Fonte PV"_.

---

## v1.3.3-pro — 1 June 2026 (build 37)

### New Features (builds 24–37 — 1 June 2026)
- **i18n literal keys (boost) fixed** in ES/FR/DE/IT; race condition on initial WebUI load resolved.
- **Shelly polling** reduced from 1000 ms to 20 000 ms — WebUI loads instantly without timeouts.
- **Channel 1 not starting after reboot** and OFF button sometimes ignored by scheduler — both fixed.
- **WebUI polling** reduced from 500 ms to 2000 ms — no timeouts, no console errors.
- **Universal proportional algorithm**: adaptive thresholds based on % of `rated_load_w`, guaranteed anti-overshoot, reduced cooldowns.
- **AUTO starts without requiring OFF→AUTO** cycle; interface 5–6× faster (GZIP 82%); inverter dropdown fixed after reboot.

## v1.3.3-pro — 1 June 2026 (build 23)

### New Features (build 23 — 1 June 2026)
- **Medidor de Carga Real (PRO)**: novo subsistema `LoadMeter` que liga um **Shelly Plug/1PM (Gen1, Gen2, Gen3)** em série com a resistência/diverter para medir a potência real consumida, substituindo a estimativa calculada por `(duty/255) × rated_load_w`.
  - Detecção automática da geração do Shelly: tenta `/rpc/Shelly.GetStatus` (Gen2/Gen3 — campos `switch:0.apower`, `pm1:0.apower`, `pm1:0.act_power`) e fallback para `/status` (Gen1 — `meters[0].power`, `emeters[0].power`).
  - Autenticação HTTP Basic opcional (username + password).
  - Polling a cada 2s; fallback automático para estimativa PWM se o medidor ficar sem resposta por >5s.
  - Flag `load_power_from_meter` exposta no GET `/api/status` para saber se o valor é real ou estimado.
  - UI completa no separador **Medidores** (secção "Medidor de Carga Real PRO"): enable toggle, campo IP, campos de autenticação, indicador de leitura ao vivo.
  - Persistência completa em SPIFFS (`/config.json`). Password nunca enviada em claro para o browser (mascarada com `********`).

## v1.1.3-lite — 1 June 2026

### New Features
- **External Load Meter (LITE)**: connect a Shelly Plug or 1PM (Gen1/Gen2/Gen3) in series before the SolarDiverter to measure real consumed power. Replaces PWM estimate — REAL badge in energy flow dashboard, live reading panel in WebUI.
- **i18n HTML rendering fix**: hints with `<code>`, `<strong>`, `<br>` tags now render correctly in WebUI (was showing raw HTML text).
- **Energy flow REAL badge**: Resistência node shows green REAL badge when load meter is active.
- **load-meter-live panel**: moved outside form element; flex layout with ⚡ icon and live watt reading.

---

## v1.3.3-pro (Stable) — 15 May 2026 (build 18)

### Melhorias (build 18 — 15 May 2026)
- **WiFi Setup — IP atribuído exibido imediatamente**: durante a configuração inicial, o dispositivo testa a ligação WiFi antes de reiniciar (mantendo o AP activo por até 20s). Se a ligação for bem-sucedida, o IP obtido é exibido em destaque na página de confirmação e uma aba com esse IP é aberta automaticamente no browser. Elimina a necessidade de consultar o router ou usar mDNS para descobrir o IP após configuração. Implementado tanto na versão LITE como PRO.

## v1.3.3-pro (Stable) — 12 May 2026 (build 17)

### New Features (build 17 — 12 May 2026)
- **Bateria AC Acoplada — Marstek Venus E via Modbus TCP**: nova secção no separador Medidores permite configurar uma bateria AC independente (sem inversor híbrido). Suporta:
  - **Marstek Venus E v3** — porta Ethernet nativa, ligação directa ao router (Modbus TCP, IP:502, slave 1, SOC reg 32104 ÷10, potência reg 32102 int16).
  - **Marstek Venus E v1/v2** — via conversor RS485→TCP (ex: Elfin-EW11), registos 34002/30001.
  - Todos os registos Modbus configuráveis via UI (secção avançada colapsável) para compatibilidade com outros modelos de bateria.
  - Quando ativa, o SOC e a potência da bateria AC substituem os valores do inversor principal em `battery_soc` e `battery_power_w` — a **protecção de descarga** (`battery_discharge_threshold_w`), **SOC mínimo** e **modo prioridade bateria** já configurados actuam automaticamente sem necessidade de alterações adicionais.
  - Polling a cada 5s (backoff para 15s após 3 falhas consecutivas); timeout de dados 60s; `ac_battery_error` exposto no `/api/status`.
  - Sinal de potência: positivo = a carregar, negativo = a descarregar (convenção SolarDiverter).
  - Estado ao vivo (SOC%, Potência W, Online/Erro) visível directamente na secção de configuração.
  - Suporte completo GET/POST `/config` e GET `/api/status` com campo `source_battery_status`.

## v1.3.3-pro (Stable) — 12 May 2026 (build 15)

### Correções (builds 12–15 — 12 May 2026)
- **MQTT — slider de boost causava entidades momentaneamente indisponíveis** (build 15): ao mover o slider `boost_duration` no HA, o PubSubClient desligava e o broker publicava o LWT "offline" — entidades unavailable durante ~1-2s. Causa raiz: buffer de 1024 bytes partilhado entre RX e TX; publicar o estado imediatamente após receber o comando causava colisão RX/TX → overflow → desconexão. Corrigido: buffer 1024 → 2048 bytes (`setBufferSize(2048)`) + delay de 100ms antes de publicar a resposta (`pending_publish_after_ms_`).
- **BOOST via HA não funcionava** (build 14): o handler MQTT de `mode` cancelava o boost em qualquer comando, incluindo quando a entidade SELECT re-confirmava o modo actual (ex: `mode=AUTO` estando já em AUTO). Corrigido: o boost só é cancelado quando `new_mode != g_config.pwm.mode`.
- **BOOST — expiração não respeitava modo por canal** (build 14): ao expirar, o firmware repunha sempre `LoadMode::AUTO` independentemente do modo anterior. Corrigido: cada canal regressa ao `ch_boost_prev_mode[i]` guardado antes do boost.
- **OLED — ecrã BOOST activo** (build 13): quando BOOST está activo, o display muda automaticamente para ecrã dedicado (`⚡ BOOST ACTIVO`) com duty% em fonte grande, barra de progresso e tempo restante. Regressa ao ecrã ENERGY automaticamente ao terminar.
- **MQTT — throttle de publicação 5s → 2s** (build 13): intervalo mínimo entre publicações periódicas de estado reduzido para 2000ms, melhorando responsividade no HA.
- **MQTT — publicação imediata após comando** (build 12): após qualquer comando recebido (`mode`, `boost`, `manual_duty`, etc.), o estado é publicado no mesmo ciclo (< 100ms). HA confirma instantaneamente sem reenvio.
- **MQTT — publicação imediata após reconexão** (build 12): `pending_state_publish_ = true` definido logo após ligação bem-sucedida; evita entidades "unavailable" até ao próximo ciclo de 5s.
- **Boot protection — apenas bloqueia `mode=OFF`** (build 12): anteriormente todos os comandos `mode` eram bloqueados 30s após boot. Agora só `OFF` é bloqueado (evita mensagem retida do HA sobrescrever o modo no arranque); `AUTO` e `MANUAL` passam imediatamente.

### Bug Fixes
- **Sensores binários MQTT sempre a OFF**: o campo `payload_on` era comparado com a string em bruto do JSON em vez do valor booleano desserializado. Todos os sensores binários (boost ativo, prioridade bateria, modo AUTO, etc.) passaram a reportar `ON`/`OFF` corretamente no Home Assistant.
- **Percentagem do BOOST inconsistente entre canais e painel Boost**: o painel de canal calculava `round(duty * 100 / 255)` (arredondamento JS) mas a API C++ usava truncagem inteira `(duty * 100) / 255`. Corrigido com `roundf()` no C++ para alinhar com `Math.round()` do JS; o valor de entrada é agora preservado em `g_system_state.boost_duty_pct` sem perda de arredondamento.
- **Modo Boost bloqueado quando modo global estava OFF**: a lógica de `load_control.cpp` verificava `mode != AUTO` antes de executar o Boost, o que impedia o Boost de arrancar se o modo global era OFF. O caminho OFF sem Boost agora é tratado separadamente, permitindo Boost sobre modo OFF.
- **Proteção térmica TRIAC contornada durante Boost**: a verificação de temperatura máxima do TRIAC era ignorada no caminho do Boost — o aquecimento forçado continuava mesmo com o TRIAC sobreaquecido. A guarda de temperatura é agora aplicada antes de qualquer duty no modo Boost.
- **PWM a mostrar 100% no estado após desligar (modo OFF)**: o caminho OFF apenas chamava `pwm_driver_->setDuty(0)` no canal 0 legacy mas não limpava `g_system_state.ch_duty[]`. O servidor HTTP lia os valores desatualizados e reportava 100% na UI com 0 W. Corrigido: o caminho OFF percorre os 4 canais e zera tanto o hardware como o estado.
- **Histórico SOC perdido após reboot**: o ring buffer de SOC (`soc_hist`) nunca era gravado em NVS — o gráfico ficava vazio durante os primeiros 30 min após reinício. Adicionado save/load em NVS (`soc_hist`, `soc_idx`, `soc_filled`); `saveToNVS()` é agora chamado após cada amostra de SOC.
- **SOC=0 gravado indevidamente**: a guarda `soc_pct < 0.0f` permitia que SOC=0 fosse gravado quando não existe bateria configurada, produzindo uma linha plana a 0% no gráfico. Corrigido para `soc_pct <= 0.0f`.
- **Potência exibida no Diverter inconsistente com configuração**: quando o campo global "Potência Nominal Carga" era alterado, os canais PWM com `rated_load_w` igual ao valor anterior não eram sincronizados. Corrigido: ao guardar, canais com o valor anterior são automaticamente atualizados para o novo valor global.
- **Modo de trabalho revertia no HA após comando MQTT**: `processMQTT()` chamava `publishState(..., config_)` imediatamente após `mqtt_mgr_.update()` — o callback já tinha alterado `g_config.pwm.mode`, mas `config_` (cópia local) ainda tinha o valor antigo. O HA recebia o modo anterior e revertia o select. Corrigido: `config_.pwm.mode`, `.manual_duty` e `.max_duty` são agora sincronizados a partir de `g_config` antes de cada `publishState` em `processMQTT()`.
- **Boost regressava sempre a 80% ao ativar pelo HA**: o endpoint HTTP `POST /api/boost` usava `doc["duty_pct"] | 80` como fallback — quando o HA envia o switch ON sem `duty_pct` no payload, o duty forçava 80% ignorando o valor configurado. Corrigido: fallback alterado para `g_system_state.boost_duty_pct` (último valor configurado pelo utilizador).
- **Valores de potência fictícios sem fonte de dados**: ao configurar "Nenhum" como fonte, os campos `solar_production_w`, `grid_power_w`, `excess_power_w`, etc. mantinham os últimos valores lidos de uma sessão anterior (ou valores simulados). Corrigido: em `updatePower()`, quando `type == "none"`, todos os valores de potência são explicitamente zerados e `source_error`/`data_timeout` são limpos.
- **Estado da fonte "Nenhum" com cor verde/vermelha e IP**: a área de estado mostrava a fonte com classe CSS `online`/`offline` e tentava anexar IP mesmo para `type == "none"`. Corrigido: quando `source_type === 'none'`, mostra "Sem fonte de dados configurada" com estilo neutro (sem cor) e sem IP.

### New Features
- **Opção "Nenhum" na configuração de fonte**: utilizadores sem leitura solar/rede podem agora seleccionar "Nenhum" (Sem fonte de dados) no seletor de inversor/fonte. O diverter funciona em modo MANUAL ou BOOST sem tentar ligar a qualquer dispositivo. O modo AUTO não fica disponível.

### Deployment
- Pasta: [releases/v1.3.3-pro/](releases/v1.3.3-pro/)
- Firmware: `firmware_pro.bin` — 1 388 048 bytes (Flash: 88.3%)
- Build: `1.3.3-pro-build17`
- SHA256: `816A43416A547864E7DF5DF8E442343A3CF0FB0C72F6689164AD5F8EF8D8BD6D`

---

## v1.3.2-pro (Stable) — 7 May 2026

### New Features
- **8 slots de sondas DS18B20**: subiu de 5 para 8 sensores no barramento 1-Wire (água, TRIAC, ambiente, extra1..extra5). Os novos slots (`extra4`, `extra5`) são totalmente configuráveis via UI com nome editável e atribuição de endereço, alinhados com o limite prático do GPIO2 partilhado.
- **Nome do sensor de Ambiente editável**: novo campo `env_name` permite renomear o sensor de ambiente na UI (até 24 caracteres). O nome é mostrado em todos os locais do dashboard e do MQTT discovery.
- **Controlo Térmico por canal PWM** (totalmente novo):
  - Cada um dos 4 canais pode associar **uma sonda** específica (água, TRIAC, ambiente, extra1..extra5) ou ficar sem sonda.
  - **Temperatura mínima**: força o canal para um *duty* mínimo configurável (0–100%) enquanto a sonda associada estiver abaixo do limiar — ideal para aquecimento por piso radiante, depósito secundário ou pré-aquecimento programado.
  - **Temperatura máxima**: ejecta o canal da cascata quando a sonda associada atinge o limiar — protege cargas térmicas individuais sem afectar os restantes canais. A cascata redistribui o duty pelos canais ainda válidos.
  - **Histerese individual** (°C) por canal evita oscilação perto dos limiares.
  - O controlo aplica-se em **modo cascata e modo single-channel** — funciona mesmo sem `cascade_enabled`.

### Compatibilidade & Prioridades
- **Backwards-compatible**: todos os novos campos têm valores seguros por defeito (sondas extra4/5 vazias, controlo térmico por canal desligado). Configurações v1.2.x carregam sem alteração.
- **Min Temp global** (`min_temp_water`) continua activo como rede de segurança para canais sem `temp_sensor_role` atribuído.
- **TRIAC Max Temp global** mantém prioridade absoluta — protecção de hardware comum a todos os canais.
- Ordem de prioridade: TRIAC Max Temp (global) > Min Temp Safety (global) > **Per-Channel Max Temp (novo)** > Cascade > **Per-Channel Min Temp (novo)**.

### Technical
- `MAX_SENSORS` 5 → 8 em `temperature_sensor.h` (~5% extra read time, ainda < 200ms typical).
- `SensorsConfig` aditivo: `extra4_id/name`, `extra5_id/name`, `env_name`.
- `PWMChannelConfig` adiciona 7 campos por canal: `temp_sensor_role` (str), `temp_min_enabled`, `temp_min_C`, `temp_min_duty` (0–255), `temp_max_enabled`, `temp_max_C`, `temp_hysteresis_C`.
- Novo helper estático `resolveChannelTempC()` em `load_control.cpp` mapeia o role string para a leitura de temperatura corrente, respeitando flags de erro de sensor.
- `applyDutyAll()` reescrito para integrar eviction (max-temp) e force (min-temp) com hysteresis state per-channel persistente entre ciclos.
- Endpoints HTTP `GET/POST /config` expõem os novos campos (`sensors.env_name`, `sensors.extra4_id/name`, `sensors.extra5_id/name`, e os 7 campos térmicos por canal em `pwm_channels[]`).
- 132 chaves de tradução adicionadas (22 chaves × 6 idiomas: PT/EN/ES/FR/DE/IT).
- Bumped: `SOLARDIVERTER_VERSION_MAJOR/MINOR/PATCH 1/3/0`, `SOLARDIVERTER_VERSION "1.3.0-pro"` em `pro/include/version.h`.

### Hardware (Recomendação)
- O DS18B20 pode operar a 5V (melhor margem de ruído em cabos longos), mas o **resistor pull-up de 4.7 kΩ no pino de dados deve ir ao 3,3V** (não ao 5V), para proteger a entrada do GPIO2 do ESP32 (VIH máx ≈ 3,6V). Esta nota aplica-se à configuração actual descrita pelo utilizador (VCC 5V + pull-up 4,7k para 5V).

### Deployment
- Pasta: [releases/v1.3.0-pro/](releases/v1.3.0-pro/) — `firmware_pro.bin`, `spiffs.bin`, `flash.bat`, `erase.bat`, `esptool.exe`.

---

## v1.2.0-pro (Stable) — 29 April 2026

### New Features
- **Cascata Multi-Canal (Multi-Channel Cascade)**: Distribuição automática do excedente solar por múltiplas cargas em sequência. Quando o canal 1 atinge o limiar de transbordo (`spillover_on_pct`, default 90%), o excedente passa para o canal 2, depois para o 3 e 4. Permite controlar até 4 cargas independentes (ex.: cilindro → climatização → carro elétrico → bomba de piscina).
- **Histeresse anti-oscilação**: Cada canal tem dois limiares — `spillover_on_pct` (90% default) e `spillover_off_pct` (80% default), evitando ligar/desligar repetidamente perto do ponto de transbordo.
- **Ordem de cascata configurável** via Web UI: o utilizador define a sequência de prioridade dos canais (1 → 4) sem mexer em hardware.
- **Por-canal**: nome, potência nominal (W), duty máximo, ordem na cascata, limiar ON %, limiar OFF % — tudo configurável via interface web (aba **Canais PWM**).
- **6 idiomas**: traduções completas para PT/EN/ES/FR/DE/IT da nova UI de cascata.

### Compatibilidade & Prioridades
- **Backwards-compatible**: `cascade_enabled = false` por defeito → comportamento idêntico a v1.1.x (apenas Canal 1 é controlado).
- **Schedules** continuam a sobrepor-se à cascata no canal alvo do agendamento (sem alteração).
- **Min Temp Safety** mantém prioridade absoluta (nível 6) sobre cascata e AUTO (nível 10).
- **Peak Shaving** e **Battery Priority** aplicam-se ANTES da distribuição em cascata — primeiro decide-se o `current_duty_` global, depois espalha-se pelos canais.

### Technical
- Novos campos persistidos em `/config.json` SPIFFS: `pwm_cascade_enabled` (bool) e por-canal `order` (1–4), `spillover_on_pct` (10–100), `spillover_off_pct` (0–99).
- Endpoints HTTP `GET/POST /config` actualizados com os novos campos no array `pwm_channels[]`.
- Centralização: novo helper `LoadControl::applyDutyAll()` substitui todas as 15 chamadas `pwm_driver_->setDuty(current_duty_)` no AUTO path — single source of truth para distribuição multi-canal.
- Bumped: `SOLARDIVERTER_VERSION_MAJOR/MINOR/PATCH 1/2/0`, `SOLARDIVERTER_VERSION "1.2.0-pro"` em `pro/include/version.h`.

### Deployment
- Pasta: [releases/v1.2.0-pro/](releases/v1.2.0-pro/) — `firmware_pro.bin` (1,235,856 B / 39% Flash), `spiffs.bin` (917,504 B), `flash.bat`, `erase.bat`, `esptool.exe`.
- ZIP: [releases/v1.2.0-pro.zip](releases/v1.2.0-pro.zip).
- **Migração**: configuração existente é totalmente preservada. Após `Save All` no novo firmware, os campos de cascata ficam gravados com defaults seguros (`cascade_enabled=false`).

---

## v1.1.3-pro (Stable) — 26 April 2026

### Bug Fixes
- **NVS persistence (CRÍTICO)**: `source.profile_id` (marca/modelo do inversor) agora é gravado e restaurado em NVS via novo par `setStr/getStr "src_profile"` em `pro/include/nvs_config.h`. Antes, após reinício, o dropdown da UI mostrava "-- Selecione a marca --" mesmo quando a fonte de dados estava operacional.
- **TCP socket leak (HTTP drivers)**: Corrigido em todos os drivers HTTP (`shelly_http`, `shelly_gen3`, `shelly_3em`, `shelly_pro`, `fronius`, `freeds`, `freepocket`, `easyhan`, `enphase_envoy`). Agora todos têm `client.setTimeout(2000)`, `http.setTimeout(2000)` e `client.stop()` em todos os caminhos de saída — elimina esgotamento de sockets após uptime prolongado.

### Safety
- **Modo Prioridade Bateria** agora ON por defeito de fábrica (`config.h`, `config_manager.h`, `nvs_config.h`). Evita descarga acidental da bateria em sistemas híbridos no primeiro arranque.

### UI / UX
- **Configuração da fonte**: Campos *Porta* e *Modbus ID* (principal + PV1 + PV2) ocultos por defeito — só visíveis para protocolos Modbus/SunSpec.
- **Modbus Scanner**: Encapsulado em `<details><summary>` colapsado por defeito.
- **Aba Sensores**: 5 sub-secções com fundos coloridos e bordas laterais (azul / verde / âmbar / lilás) para separação visual clara.
- **Aba Rede**: 3 blocos coloridos (azul=WiFi, verde=DHCP/IP, âmbar=DNS) seguindo o mesmo padrão.

### Technical
- Bumped: `SOLARDIVERTER_VERSION_PATCH 3`, `SOLARDIVERTER_VERSION "1.1.3-pro"` em `pro/include/version.h`.
- Sem migração necessária — NVS legado continua válido; após `Save All`, o `src_profile` fica gravado.
- Build: PlatformIO `espressif32 6.12.0`, ArduinoJson 7.4.2, partição `huge_app.csv` (3MB app / 1MB SPIFFS).

### Deployment
- Pasta: [releases/v1.1.3-pro/](releases/v1.1.3-pro/) — `firmware_pro.bin` (1,232,576 B), `spiffs.bin` (917,504 B), `flash.bat`, `esptool.exe`, `data/`.
- ZIP: [releases/v1.1.3-pro.zip](releases/v1.1.3-pro.zip) (≈7.0 MB).
- Validado em ESP32 PRO @ COM4 — firmware + SPIFFS gravados com sucesso.

---

## v1.1.2 (Stable) — 23 April 2026

### Bug Fixes
- **Schedules**: Corrigido problema onde checkbox "Usar sensor temp." revertia para ativado após guardar
- **SPIFFS persistence**: Campos `use_temp_sensor` e `channel_id` agora persistem corretamente no SPIFFS

### New Features  
- **Multi-Channel PWM**: Seletor de canal (Canal 1-4) em cada schedule individual
  - Canal 1 = GPIO 25 (Geral), Canal 2 = GPIO 26, Canal 3 = GPIO 33, Canal 4 = GPIO 5
  - Configuração unificada nos schedules — Canal 1 removido da seção multi-canal para evitar duplicação
- **SMA WebConnect HTTP Authentication**: 
  - Campo porta agora configurável (9080 por defeito ou 80 para firmware antigo)
  - Suporte completo para login WebConnect (`User`/`Installer` + password)
  - Session management automático — re-login em caso de expiração da sessão
- **UI Polish**: Canal 1 (Geral) oculto na seção "Canais PWM Adicionais (2–4)" para eliminar confusão com "Parâmetros de Controlo"

### Technical
- **Config chain**: `use_temp_sensor` e `channel_id` agora salvam/carregam via config.h → config_manager.h → http_server.cpp → script.js
- **Load control**: `processSchedules()` agora usa `setDuty(channel_id, duty)` em vez de `setDuty(duty)` genérico
- **SMA driver**: Login via POST `/dyn/login.json`, dados via POST `/dyn/getDashValues.json?sid=<session>`

### Deployment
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
