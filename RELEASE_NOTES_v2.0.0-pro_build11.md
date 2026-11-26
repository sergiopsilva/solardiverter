========================================
SolarDiverter PRO v2.0.0 — build 11
========================================

Data de lançamento: 2026-11-09
Build: 2.0.0-pro-build11
Release anterior publicada: v1.3.3-pro-build40

FIRMWARE INFO
-------------
Versão: 2.0.0 (build 11)
Tamanho: 1 427 296 bytes (~1,36 MB)
Flash Usage: ~90,3% de 1,50 MB (OTA: 2 partições de app de 1,5 MB)
Plataforma: ESP32 (Espressif32)
Framework: Arduino

SPIFFS INFO
-----------
Tamanho: 917 504 bytes (896 KB)
Partição: 0x310000 (spiffs)
Conteúdo: apenas ficheiros da Web UI (sem config.json)

NOVO NA BUILD 11 (vs build 10)
------------------------------
AUTH — Lockout POR IP
- Os contadores de falha e o lockout deixam de ser globais e passam a
  ser POR IP (até 4 IPs rastreados, com evicção do mais antigo).
- Um cliente sem credenciais (bots, browser sem cache, scripts)
  bloqueia-se a si próprio SEM bloquear o dono com credenciais válidas.
- Cada falha é registada nos logs com o IP de origem:
  "Failed login attempt 1/3 from 192.168.1.x".
- Mantido: 3 falhas em 5 min → lockout 25 s; atraso de 2 s por falha;
  login válido limpa o contador do IP. Mensagens 429 específicas por IP.
- SECURITY.md atualizado.

NOVO NA BUILD 10 (vs build 9)
-----------------------------
MIN-TEMP SOBREPÕE-SE ÀS PROTEÇÕES DE BATERIA (opção, default ON)
- Nova checkbox "Sobrepõe-se às proteções de bateria e agendamentos" na
  secção Temperatura Mínima de Segurança. Quando ativa, o aquecimento de
  segurança funciona mesmo com a bateria abaixo do SOC mínimo ou em
  descarga (pode gastar bateria para garantir água quente; a proteção de
  bateria pode ser configurada no próprio inversor). Os agendamentos
  passam a ter o floor do min-temp como mínimo.
- Invariantes mantidos (sempre acima): peak shaving (potência contratada
  — log novo "Peak Shaving sobrepõe-se ao MinTemp"), corte térmico do
  TRIAC e data timeout.
- FIX: o aviso "SEGURANÇA TEMP. MÍNIMA ACTIVA" já não fica preso a
  mostrar com PWM 0 (flag limpa nos early-returns: BOOST, OFF, data
  timeout, corte térmico).
- UI: aviso da secção de bateria atualizado em 6 línguas.
- Config: campo novo min_temp_override_all em /config (GET/POST),
  config.json e NVS; i18n em 6 línguas.

NOVO NA BUILD 9 (vs build 8)
----------------------------
NOVA FONTE: GoodWe SEMS Portal Cloud (goodwe_sems)
- Lê inversores GoodWe ANTIGOS (série DNS/DT, ex: GW3000-DNS com módulo
  WiFi "Solar-WiFi") que NÃO suportam Modbus TCP, através da nuvem SEMS
  Portal (a mesma API da app oficial):
  • Login API v3 (www.semsportal.com/api/v3/Common/CrossLogin) com
    fallback automático SEMS+ (semsplus.goodwe.com, password =
    base64(md5)).
  • Re-login automático quando o token expira; backoff de 5 min após
    3 falhas; poll a cada 30 s.
  • Deteção de dados obsoletos (lastUpdateTime > 15 min) → a fonte falha
    e o DATA TIMEOUT do sistema força PWM = 0 em modo AUTO.
  • pgrid SEMS (+exporta) convertido para a convenção do SolarDiverter
    (+importa).
- UI: novo modelo "SEMS Portal Cloud (qualquer série)" na marca GoodWe
  (tab Leitor de Energia) — campos conta, palavra-passe SEMS e ID da
  central (powerStationId). Campos IP/porta escondidos para este tipo.
- Limitação: o inversor envia para a nuvem a cada ~3–5 min, por isso os
  valores têm essa idade máxima (delay inerente ao cloud; para dados
  locais em tempo real é preciso EzLogger Pro).

NOVO NA BUILD 8 (vs build 7)
----------------------------
FIX — sliders do Boost já não são "pisados" pelo polling de estado
- Os valores deixam de saltar para trás 1–2 s depois de arrastar os
  sliders do Boost (nível % e duração). A sincronização só acontece
  quando o valor do dispositivo muda de facto.
- Apenas FS/UI: firmware recompilado com BUILD_NUMBER 8 (código idêntico
  ao build 7); SPIFFS regenerado. QA completo executado no build 7:
  modos OFF/AUTO/MANUAL persistem entre reinícios; Boost ativa/cancela
  corretamente; canais PWM seguem o duty; CSRF/segredos/JSON de UI OK.

RESUMO v2.0.0 (vs v1.3.6 — última versão 1.x)
---------------------------------------------
- SEGURANÇA (hardening IoT): CSRF obrigatório (header X-SolarDiverter)
  em todos os POSTs; rate limiting 25 req/s; OTA seguro (auth ativa +
  verificação MD5); password mínima de 8 caracteres; sanitização XSS de
  nomes/duckdns/ntp; AP de setup WPA2 (password "solardiverter");
  /setup_config só em modo SETUP; segredos mascarados nos logs; novo
  documento SECURITY.md.
- BOOTSTRAP OTA: /update e /update-spiffs isentos do header CSRF para
  permitir atualizar remotamente dispositivos com UI antiga (pré-v2.0).
  Fluxo: v1.3.6 remoto → firmware → reboot → spiffs.bin → UI nova.
- FIX — ota.html: a página OTA dedicada agora envia o header CSRF
  (antes o upload falhava com "Security header missing").
- FIX — canal preso após Boost: canal em BOOST após reboot reverte para
  o modo global; expiração/cancelamento de boost restauram e GRAVAM os
  modos por canal; Boost a 0% é ignorado/cancelado.
- FIX — hora: o relógio já não "desconfigura" ~24 h após o boot
  (re-sync NTP com configTzTime, mantendo o fuso horário).
- SCHEDULE + Tmax: com "Libertar canal para AUTO quando T ≥ máx"
  ativo, o canal usa o excedente solar real durante o resto da janela do
  horário (antes só retomava no fim do horário). Histerese de 0,5 °C.
- FIX — use_auto_on_tmax agora é persistido corretamente (GET/POST
  /config) — antes ficava sempre false no firmware.
- PERFIS DEYE/SUNSYNK validados contra fontes externas; NOVO preset
  deye_sg04lp3 (híbrido 3F SUN-8/12K-SG04LP3); deye_sun com bateria
  (reg 190) e carga (reg 178).
- SOLARMAN V5: Deye/Sunsynk e Sofar via logger Solarman (porta 8899)
  com o protocolo proprietário V5 (frames A5…15) — Modbus ID = 1, SN do
  LOGGER (campo novo na UI). Registos confirmados para o
  SUN-6K-SG05LP1-EU-AM2-P (grid 169, PV1 186, SOC 184, bateria 190,
  carga 178). O logger aceita 1 cliente de cada vez.

CONTEÚDO DO PACOTE
------------------
| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| firmware_pro.bin | Firmware PRO v2.0.0 build 11 (1 427 296 bytes) | 0x10000 |
| spiffs.bin | Web UI (896 KB) | 0x310000 |
| bootloader.bin | Bootloader | 0x1000 |
| partitions.bin | Tabela de partições OTA | 0x8000 |
| boot_app0.bin | App OTA | 0xe000 |
| flash.bat | Flash completo (erase + tudo) — flash.bat COM4 | — |
| flash_spiffs.bat | Flash só do SPIFFS | — |
| esptool.exe | Ferramenta de flash (incluída) | — |
| checksums.txt | Checksums MD5 de todos os bins | — |
| INFO.txt / README.md / CHANGELOG.md / SECURITY.md | Documentação | — |

COMO ATUALIZAR (dispositivo remoto via DNS/DuckDNS)
---------------------------------------------------
1. Enviar firmware_pro.bin pela UI (Sistema → Firmware).
2. Esperar o reboot (~30 s).
3. Enviar o spiffs.bin pela UI.
4. Após o reboot, a UI nova fica instalada.

NOTA: dispositivos com tabela de partições SEM OTA não aceitam OTA de
firmware — nesses casos atualizar por USB com o flash.bat.

FLASH LOCAL (USB)
-----------------
1. Ligar o ESP32 por USB.
2. flash.bat COM4 (ajustar a porta).
3. Aguardar ~30–60 s.
DICA: preservar a config num reflash USB — exportar /config/export antes
e importar em /config/import depois.

FIRST BOOT BEHAVIOR
-------------------
After fresh install (erase_flash + write_flash):
- Device creates WiFi AP: "SolarDiverter-Setup"
- Password: solardiverter
- Access: http://192.168.4.1
- Configure WiFi in Setup tab

CHANGES FROM v1.3.6
-------------------
See CHANGELOG.md (v2.0.0-pro sections — build 47 a build 11)
