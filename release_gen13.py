# -*- coding: utf-8 -*-
"""Gera a release v2.0.0-pro_build13 (FIX: Boost perdia valores com reboot/corte antes do save diferido)."""
import hashlib, os, shutil, zipfile

SRC = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build12"
DST = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build13"
BUILD = r"d:\SolarDiverter_OK_01_06_2026\pro\.pio\build\esp32dev"

log = []
def out(m):
    log.append(m)
    print(m, flush=True)

if os.path.exists(DST):
    shutil.rmtree(DST)
shutil.copytree(SRC, DST)
out("pasta copiada da build12")

bins = {
    "firmware_pro.bin": os.path.join(BUILD, "firmware.bin"),
    "spiffs.bin": os.path.join(BUILD, "spiffs.bin"),
    "bootloader.bin": os.path.join(BUILD, "bootloader.bin"),
    "partitions.bin": os.path.join(BUILD, "partitions.bin"),
    # boot_app0.bin é estático — mantém-se o que já vem copiado da build12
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
Build: 2.0.0-pro-build13

WHAT'S NEW IN BUILD 13 (vs build 12)
------------------------------------
- FIX — Boost continuava a nao memorizar com reboot/corte de energia
  rapido: MQTT boost_power / boost_duration / boost (ativacao) e HTTP
  /api/boost so marcavam a config como "dirty" e a gravacao acontecia
  30 s depois. Um reboot ou corte de energia nessa janela descartava
  as alteracoes e os valores voltavam ao estado anterior (80% / 60min
  na primeira utilizacao).
- Agora esses caminhos gravam o config.json IMEDIATAMENTE
  (ConfigManager::save), mantendo o rate-limit interno de 2 s.
- Testado no dispositivo: mudar via /api/boost + reboot imediato ->
  valores mantidos apos o boot.

WHAT'S NEW IN BUILD 12 (vs build 11)
------------------------------------
- FIX — Potencia do Boost voltava sempre a 80% apos reboot: agora e
  persistida no config.json (campos globais boost_duty_pct e
  boost_duration_min) e restaurada no arranque.
- Persistencia em todos os caminhos: MQTT boost_power / boost_duration
  / boost (ativacao), HTTP /api/boost e POST /config.
- UI: os sliders do painel Boost gravam o valor mal mudam (onchange ->
  POST /config) — nao e preciso ativar o Boost para guardar.

FIRMWARE INFO
-------------
Version: 2.0.0 (build 13)
Flash Usage: ~90.4% of 1.50 MB (OTA: 2x 1.5 MB app partitions)
Platform: ESP32 (Espressif32)
Framework: Arduino

SPIFFS INFO
-----------
Size: {fs} bytes (896 KB)
Partition: spiffs (Web UI files only, no config.json)
Nota: o SPIFFS NAO mudou na build 13 — quem ja tem a build 12 instalada
so precisa do firmware_pro.bin.

FIRST BOOT BEHAVIOR
-------------------
After fresh install (erase_flash + write_flash):
- Device creates WiFi AP: "SolarDiverter-Setup"
- Password: solardiverter
- Access: http://192.168.4.1
- Configure WiFi in Setup tab

CHANGES FROM v1.3.6
--------------------
See CHANGELOG.md (v2.0.0-pro sections — build 1 a 13)
""".format(fs=fs)
open(os.path.join(DST, "INFO.txt"), "w", encoding="utf-8").write(info)
out("INFO.txt escrito")

readme = """# SolarDiverter PRO v2.0.0 — build 13

**Data:** 10 November 2026 · **Firmware:** `2.0.0-pro` (build 13) · **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 12)

| Área | Descrição |
|------|-----------|
| FIX — Boost não memorizava (reboot/corte rápido) | MQTT (`boost_power`, `boost_duration`, `boost`) e `/api/boost` agora gravam o `config.json` **imediatamente**. Antes a gravação acontecia 30 s depois — um reboot ou corte de energia nessa janela descartava as alterações e o Boost voltava ao estado anterior (80% / 60 min na primeira utilização). |
| SPIFFS inalterado | Quem já tem a build 12 instalada **só precisa de atualizar o firmware**. |

## Novidades da build 12 (vs build 11)

| Área | Descrição |
|------|-----------|
| FIX — Boost Power persistida | A potência do Boost definida (slider da UI ou `boost_power` no HA) já não volta a 80% após reboot — persistida no `config.json` e restaurada no arranque. |
| UI | Os sliders do painel Boost gravam o valor mal mudam — não é preciso ativar o Boost para guardar. |

## Como atualizar um dispositivo remoto (via DNS/DuckDNS)

1. Enviar **`firmware_pro.bin`** pela UI.
2. Esperar o reboot (~30 s).
3. Se o dispositivo ainda não tiver a UI da build 12, enviar também o **`spiffs.bin`**.
4. Após o reboot, a UI nova fica instalada.

> ⚠️ **Dispositivos com tabela de partições sem OTA** não aceitam OTA de firmware — nesses casos o firmware só se atualiza por **USB** com o `flash.bat`.

## Conteúdo do pacote

| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| `flash.bat` | Flash completo (erase + tudo) — uso: `flash.bat COM4` | — |
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 13 ({fw} bytes) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB, inalterada da build 12) | `0x310000` |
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
