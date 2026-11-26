# -*- coding: utf-8 -*-
"""Gera a release v2.0.0-pro_build12 (FIX: potencia do Boost persistida após reboot)."""
import hashlib, os, shutil, zipfile

SRC = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build11"
DST = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build12"
BUILD = r"d:\SolarDiverter_OK_01_06_2026\pro\.pio\build\esp32dev"

log = []
def out(m):
    log.append(m)
    print(m, flush=True)

if os.path.exists(DST):
    shutil.rmtree(DST)
shutil.copytree(SRC, DST)
out("pasta copiada da build11")

bins = {
    "firmware_pro.bin": os.path.join(BUILD, "firmware.bin"),
    "spiffs.bin": os.path.join(BUILD, "spiffs.bin"),
    "bootloader.bin": os.path.join(BUILD, "bootloader.bin"),
    "partitions.bin": os.path.join(BUILD, "partitions.bin"),
    # boot_app0.bin é estático — mantém-se o que já vem copiado da build11
}
for name, src in bins.items():
    data = open(src, "rb").read()
    open(os.path.join(DST, name), "wb").write(data)
    out("%s: %d bytes" % (name, len(data)))

lines = []
for name in ["bootloader.bin", "boot_app0.bin", "firmware_pro.bin", "partitions.bin", "spiffs.bin"]:
    md5 = hashlib.md5(open(os.path.join(DST, name), "rb").read()).hexdigest()
    lines.append("%s  %s" % (md5, name))
open(os.path.join(DST, "checksums.txt"), "w", encoding="utf-8").write("\n".join(lines) + "\n")
out("checksums.txt regenerado")

shutil.copy(r"d:\SolarDiverter_OK_01_06_2026\CHANGELOG.md", os.path.join(DST, "CHANGELOG.md"))
shutil.copy(r"d:\SolarDiverter_OK_01_06_2026\SECURITY.md", os.path.join(DST, "SECURITY.md"))
out("CHANGELOG.md + SECURITY.md copiados")

fw = os.path.getsize(os.path.join(DST, "firmware_pro.bin"))
fs = os.path.getsize(os.path.join(DST, "spiffs.bin"))

info = """========================================
SolarDiverter PRO v2.0.0
========================================

Release Date: 2026-11-10
Build: 2.0.0-pro-build12

WHAT'S NEW IN BUILD 12 (vs build 11)
------------------------------------
- FIX — Potencia do Boost volta sempre a 80% apos reboot: a potencia
  definida pelo utilizador (slider do painel Boost ou entidade
  boost_power no Home Assistant) era ignorada no reboot porque vivia
  apenas em RAM. Agora e persistida no config.json (campos globais
  boost_duty_pct e boost_duration_min) e restaurada no arranque.
- Persistencia em todos os caminhos: MQTT boost_power / boost_duration
  / boost (ativacao), HTTP /api/boost e POST /config.
- UI: os sliders do painel Boost gravam o valor mal mudam (onchange ->
  POST /config) — nao e preciso ativar o Boost para guardar.
- Configs antigas mantem-se (defaults 80% / 60 min na primeira leitura).

WHAT'S NEW IN BUILD 11 (vs build 10)
------------------------------------
- AUTH — lockout POR IP: contadores de falha e lockout passam a ser por
  IP (ate 4 IPs rastreados). Um cliente sem credenciais (bots, browser
  sem cache, scripts) bloqueia-se a si proprio SEM bloquear o dono.
  Cada falha regista o IP de origem nos logs:
  "Failed login attempt 1/3 from 192.168.1.x".
- Mantido: 3 falhas em 5 min -> lockout 25 s; atraso 2 s por falha;
  login valido limpa o contador do IP.

WHAT'S NEW IN BUILD 10 (vs build 9)
-----------------------------------
- MIN-TEMP SOBREPOE-SE A BATERIA (opcao, default ON): nova checkbox na
  seccao Temperatura Minima de Seguranca. Quando ativa, o aquecimento
  de seguranca funciona mesmo com a bateria abaixo do SOC minimo ou em
  descarga. Peak shaving e corte termico do TRIAC continuam SEMPRE
  protegidos.
- FIX: aviso "SEGURANCA TEMP. MINIMA ACTIVA" ja nao fica preso com
  PWM 0.

WHAT'S NEW IN BUILD 9 (vs build 8)
-----------------------------------
- NOVA FONTE: GoodWe SEMS Portal Cloud (goodwe_sems) — le o inversor
  atraves da nuvem SEMS (mesma API da app), para inversores sem Modbus
  TCP local (ex: serie DNS/DT com modulo WiFi Solar-WiFi). Login v3 +
  fallback SEMS+; re-login automatico; deteccao de dados obsoletos
  (>15 min) -> falha -> PWM 0 por seguranca.

FIRMWARE INFO
-------------
Version: 2.0.0 (build 12)
Flash Usage: ~90.4% of 1.50 MB (OTA: 2x 1.5 MB app partitions)
Platform: ESP32 (Espressif32)
Framework: Arduino

SPIFFS INFO
-----------
Size: {fs} bytes (896 KB)
Partition: spiffs (Web UI files only, no config.json)
Inclui: persistencia dos sliders do Boost (onchange), aviso de bateria,
fonte GoodWe SEMS Cloud, UI do lockout por IP.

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
""".format(fs=fs)
open(os.path.join(DST, "INFO.txt"), "w", encoding="utf-8").write(info)
out("INFO.txt escrito")

readme = """# SolarDiverter PRO v2.0.0 — build 12

**Data:** 10 November 2026 · **Firmware:** `2.0.0-pro` (build 12) · **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 11)

| Área | Descrição |
|------|-----------|
| FIX — Boost Power persistida | A potência do Boost definida (slider da UI ou `boost_power` no HA) já não volta a 80% após reboot — agora é persistida no `config.json` e restaurada no arranque. |
| UI | Os sliders do painel Boost gravam o valor mal mudam — não é preciso ativar o Boost para guardar. |

## Histórico das builds 8–11 (v2.0.0)

| Área | Descrição |
|------|-----------|
| Auth por IP (build 11) | Lockout de auth por IP — um cliente sem credenciais já não bloqueia o dono; logs mostram o IP de quem falha. |
| Min-Temp override (build 10) | Nova opção (default ON): a temperatura mínima de segurança sobrepõe-se à proteção de bateria (SOC/descarga) e agendamentos. Peak shaving e corte térmico continuam sempre protegidos. |
| GoodWe SEMS Cloud (build 9) | Nova fonte: lê inversores GoodWe sem Modbus TCP local através da nuvem SEMS Portal (conta da app). |
| Sliders Boost (build 8) | FIX: sliders do Boost deixaram de ser pisados pelo polling de estado. |

## Como atualizar um dispositivo remoto (via DNS/DuckDNS)

1. Enviar **`firmware_pro.bin`** pela UI.
2. Esperar o reboot (~30 s).
3. Enviar o **`spiffs.bin`**.
4. Após o reboot, a UI nova fica instalada.

> ⚠️ **Dispositivos com tabela de partições sem OTA** não aceitam OTA de firmware — nesses casos o firmware só se atualiza por **USB** com o `flash.bat`.

## Conteúdo do pacote

| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| `flash.bat` | Flash completo (erase + tudo) — uso: `flash.bat COM4` | — |
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 12 ({fw} bytes) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB) | `0x310000` |
| `bootloader.bin` / `partitions.bin` / `boot_app0.bin` | Bootloader + tabela OTA | `0x1000` / `0x8000` / `0xe000` |
| `esptool.exe` | Ferramenta de flash (incluída) | — |
| `checksums.txt` | Checksums MD5 de todos os bins | — |
| `INFO.txt` / `CHANGELOG.md` / `SECURITY.md` | Informação, histórico e segurança | — |

## Flash local (USB)

1. Ligar o ESP32 por USB.
2. `flash.bat COM4` (ajustar a porta).
3. Aguardar ~30–60 s; o dispositivo arranca em AP `SolarDiverter-Setup` (password `solardiverter`).

> 💾 **Preservar a config num reflash USB**: exportar `/config/export` antes e importar em `/config/import` depois.
""".format(fw=fw)
open(os.path.join(DST, "README.md"), "w", encoding="utf-8").write(readme)
out("README.md escrito")

# ZIP da release
zip_path = DST + ".zip"
if os.path.exists(zip_path):
    os.remove(zip_path)
with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as z:
    for root, dirs, files in os.walk(DST):
        for f in files:
            full = os.path.join(root, f)
            z.write(full, os.path.relpath(full, os.path.dirname(DST)))
out("ZIP criado: %s (%d bytes)" % (zip_path, os.path.getsize(zip_path)))
