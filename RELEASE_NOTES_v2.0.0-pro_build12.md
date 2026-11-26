========================================
SolarDiverter PRO v2.0.0 — build 12
========================================

Data de lançamento: 2026-11-10
Build: 2.0.0-pro-build12
Release anterior publicada: v2.0.0-pro-build11

FIRMWARE INFO
-------------
Versão: 2.0.0 (build 12)
Tamanho: 1 427 760 bytes (~1,36 MB)
Flash Usage: ~90,4% de 1,50 MB (OTA: 2 partições de app de 1,5 MB)
Plataforma: ESP32 (Espressif32)
Framework: Arduino

SPIFFS INFO
-----------
Tamanho: 917 504 bytes (896 KB)
Partição: 0x310000 (spiffs)
Conteúdo: apenas ficheiros da Web UI (sem config.json)

NOVO NA BUILD 12 (vs build 11)
------------------------------
FIX — Potência do Boost voltava sempre a 80% após reboot
- A potência do Boost definida pelo utilizador (slider do painel Boost
  na UI ou entidade boost_power no Home Assistant) era ignorada no
  reboot porque vivia apenas em RAM com default fixo de 80%.
- Agora é persistida no config.json (novos campos globais
  boost_duty_pct e boost_duration_min) e restaurada no arranque.
- Persistência em todos os caminhos: MQTT boost_power / boost_duration
  / boost (ativação), HTTP /api/boost e POST /config.
- UI: os sliders do painel Boost gravam o valor mal mudam (onchange →
  POST /config) — não é preciso ativar o Boost para guardar.
- Configs antigas mantêm-se (defaults 80% / 60 min na primeira leitura).

NOVO NA BUILD 11 (vs build 10)
------------------------------
- AUTH — Lockout POR IP: os contadores de falha e o lockout deixam de
  ser globais e passam a ser POR IP (até 4 IPs rastreados, evicção do
  mais antigo). Um cliente sem credenciais (bots, browser sem cache,
  scripts) bloqueia-se a si próprio SEM bloquear o dono. Cada falha é
  registada nos logs com o IP de origem:
  "Failed login attempt 1/3 from 192.168.1.x".
- Mantido: 3 falhas em 5 min → lockout 25 s; atraso de 2 s por falha;
  login válido limpa o contador do IP.

NOVO NA BUILD 10 (vs build 9)
-----------------------------
- MIN-TEMP SOBREPÕE-SE ÀS PROTEÇÕES DE BATERIA (opção, default ON):
  nova checkbox na secção Temperatura Mínima de Segurança. Quando
  ativa, o aquecimento de segurança funciona mesmo com a bateria
  abaixo do SOC mínimo ou em descarga. Peak shaving e corte térmico do
  TRIAC continuam SEMPRE protegidos.
- FIX: o aviso "SEGURANÇA TEMP. MÍNIMA ACTIVA" já não fica preso a
  mostrar com PWM 0.

NOVO NA BUILD 9 (vs build 8)
----------------------------
- NOVA FONTE: GoodWe SEMS Portal Cloud (goodwe_sems) — lê o inversor
  através da nuvem SEMS (mesma API da app), para inversores sem Modbus
  TCP local (ex: série DNS/DT com módulo WiFi Solar-WiFi). Login v3 +
  fallback SEMS+; re-login automático; deteção de dados obsoletos
  (>15 min) → falha → PWM 0 por segurança.

CONTEÚDO DO PACOTE
------------------
| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| firmware_pro.bin | Firmware PRO v2.0.0 build 12 (1 427 760 bytes) | 0x10000 |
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
--------------------
See CHANGELOG.md (v2.0.0-pro sections — build 1 a 12)
