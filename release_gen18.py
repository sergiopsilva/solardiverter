# -*- coding: utf-8 -*-
"""Gera a release v2.0.0-pro_build18 (FIX: min_temp per-channel atuava em modo OFF)."""
import hashlib, os, shutil, zipfile

SRC = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build17"
DST = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build18"
BUILD = r"d:\SolarDiverter_OK_01_06_2026\pro\.pio\build\esp32dev"

log = []
def out(m):
    log.append(m)
    print(m, flush=True)

if os.path.exists(DST):
    shutil.rmtree(DST)
shutil.copytree(SRC, DST)
out("pasta copiada da build17")

bins = {
    "firmware_pro.bin": os.path.join(BUILD, "firmware.bin"),
    "spiffs.bin": os.path.join(BUILD, "spiffs.bin"),
    "bootloader.bin": os.path.join(BUILD, "bootloader.bin"),
    "partitions.bin": os.path.join(BUILD, "partitions.bin"),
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

info = """========================================
SolarDiverter PRO v2.0.0 — build 18
========================================

Release Date: 2026-12-05
Build: 2.0.0-pro-build18
Firmware: 2.0.0-pro ({fw} bytes) | SPIFFS: 896 KB
Plataforma: ESP32 (Arduino, espressif32 6.12)

WHAT'S NEW IN build 18 (vs build 17)
------------------------------------
FIX — Modo OFF aquecia quando a temperatura minima era atingida:
- A seguranca de temperatura minima POR CANAL (temp_min) e as bandas
  de temperatura AUTO/MANUAL forçavam o aquecimento mesmo com o modo
  global em OFF (sintoma: "em OFF, chegou a temp minima e comecou a
  aquecer a 100%").
- Corrigido: modo global OFF desliga TUDO, incluindo a seguranca de
  temperatura minima e as bandas por canal. O utilizador tem controlo
  total quando desliga o sistema.

SPIFFS INALTERADO
-----------------
Quem ja tem a build 17 instalada so precisa de atualizar o firmware.

CONTEUDO DO PACOTE
------------------
firmware_pro.bin        Firmware PRO build 18          (0x10000)
spiffs.bin              Web UI (UI nova)               (0x310000)
bootloader.bin          Bootloader                     (0x1000)
partitions.bin          Tabela OTA 2x1.5MB + 896KB     (0x8000)
boot_app0.bin           Selecao de app OTA             (0xe000)
flash.bat               Flash COMPLETO (apaga tudo) — uso: flash.bat COM4
flash_so_firmware.bat   So o firmware, SEM apagar config/UI
flash_spiffs.bat        So a Web UI (SPIFFS) — preserva config
erase.bat               Apagar toda a flash
test_connection.bat     Testar ligacao USB/porta COM
esptool.exe             Ferramenta de flash (incluida)
checksums.txt           Checksums MD5 dos bins

ATUALIZACAO REMOTA (OTA) DE DISPOSITIVOS JA EM 2.0.0
----------------------------------------------------
1. Enviar firmware_pro.bin via Web UI (tab Sistema -> update).
2. Aguardar o reboot (~30 s).
3. Enviar spiffs.bin via Web UI (se a UI ainda nao e a nova).
4. A config e preservada.

VERIFICACAO
-----------
Depois de atualizar, no tab "Sistema" deve aparecer:
    Firmware: 2.0.0-pro
    Build: 18
""".format(fw=fw)
open(os.path.join(DST, "INFO.txt"), "w", encoding="utf-8").write(info)
out("INFO.txt escrito")

readme = """# SolarDiverter PRO v2.0.0 — build 18

**Data:** 5 Dezembro 2026 · **Firmware:** `2.0.0-pro` (build 18) · **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 17)

| Área | Descrição |
|------|-----------|
| FIX — Modo OFF aquecia com temperatura mínima | A segurança de temperatura mínima por canal e as bandas de temperatura forçavam o aquecimento mesmo com o modo global em OFF. Agora OFF desliga TUDO. |
| SPIFFS inalterado | Quem já tem a build 17 instalada **só precisa de atualizar o firmware**. |

## Como atualizar um dispositivo remoto (via DNS/DuckDNS)

1. Enviar **`firmware_pro.bin`** pela UI.
2. Esperar o reboot (~30 s).
3. A config é preservada.

## Conteúdo do pacote

| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| `flash.bat` | Flash completo — uso: `flash.bat COM4` | — |
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 18 ({fw} bytes) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB) | `0x310000` |
| `bootloader.bin` / `partitions.bin` / `boot_app0.bin` | Bootloader + tabela OTA | — |
| `esptool.exe` | Ferramenta de flash | — |
| `checksums.txt` | Checksums MD5 | — |

## Flash local (USB)

1. Ligar o ESP32 por USB.
2. `flash.bat COM4`.
3. Aguardar ~30–60 s; AP `SolarDiverter-Setup` (password `solardiverter`).

> 💾 **Preservar a config num reflash USB**: exportar `/config/export` antes e importar em `/config/import` depois.
""".format(fw=fw)
open(os.path.join(DST, "README.md"), "w", encoding="utf-8").write(readme)
out("README.md escrito")

zip_path = DST + ".zip"
if os.path.exists(zip_path):
    os.remove(zip_path)
with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as z:
    for root, dirs, files in os.walk(DST):
        for f in files:
            full = os.path.join(root, f)
            z.write(full, os.path.relpath(full, os.path.dirname(DST)))
out("ZIP criado: %s (%d bytes)" % (zip_path, os.path.getsize(zip_path)))
