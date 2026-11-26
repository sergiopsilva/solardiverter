# -*- coding: utf-8 -*-
"""Gera a release v2.0.0-pro_build17 (FIX: acumulacao solar_power + sems_plant_id)."""
import hashlib, os, shutil, zipfile

SRC = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build16"
DST = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build17"
BUILD = r"d:\SolarDiverter_OK_01_06_2026\pro\.pio\build\esp32dev"

log = []
def out(m):
    log.append(m)
    print(m, flush=True)

if os.path.exists(DST):
    shutil.rmtree(DST)
shutil.copytree(SRC, DST)
out("pasta copiada da build16")

bins = {
    "firmware_pro.bin": os.path.join(BUILD, "firmware.bin"),
    "spiffs.bin": os.path.join(BUILD, "spiffs.bin"),
    "bootloader.bin": os.path.join(BUILD, "bootloader.bin"),
    "partitions.bin": os.path.join(BUILD, "partitions.bin"),
    # boot_app0.bin é estático — mantém-se o que já vem copiado da build16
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
SolarDiverter PRO v2.0.0 — build 17
========================================

Release Date: 2026-11-26
Build: 2.0.0-pro-build17
Firmware: 2.0.0-pro ({fw} bytes) | SPIFFS: 896 KB
Plataforma: ESP32 (Arduino, espressif32 6.12)

WHAT'S NEW IN build 17 (vs build 16)
------------------------------------
FIX — Valores absurdos e crescentes no PV (solar_power):
- Com a fonte principal em erro (ex.: cloud SEMS sem dados), o valor
  do PV secundario (Shelly, etc.) era SOMADO a cada ciclo sem nunca
  ser reposto — o solar_power crescia indefinidamente (600000+ W).
- Corrigido: quando a fonte principal esta em erro, as leituras da
  fonte principal sao repostas a 0 antes de somar o PV secundario.
  O valor passa a refletir apenas o PV secundario real.

FIX — ID da central GoodWe SEMS (sems_plant_id):
- O buffer era de 32 bytes, mas o powerStationId e um GUID de 36
  caracteres — o valor era truncado.
- O campo tambem nao era persistido no config.json (perdia-se a cada
  reboot).
- Corrigido: buffer alargado para 48 bytes e serializacao/leitura do
  campo adicionada ao config.json.

CONTEUDO DO PACOTE
------------------
firmware_pro.bin        Firmware PRO build 17          (0x10000)
spiffs.bin              Web UI (UI nova)               (0x310000)
bootloader.bin          Bootloader                     (0x1000)
partitions.bin          Tabela OTA 2x1.5MB + 896KB     (0x8000)
boot_app0.bin           Selecao de app OTA             (0xe000)
flash.bat               Flash COMPLETO (apaga tudo) — uso: flash.bat COM4
flash_so_firmware.bat   So o firmware, SEM apagar config/UI (para
                        quem ja tem 1.3.3-pro instalado) — uso:
                        flash_so_firmware.bat COM4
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
4. A config e preservada (build 14+ faz backup do config.json).

VERIFICACAO
-----------
Depois de atualizar, no tab "Sistema" deve aparecer:
    Firmware: 2.0.0-pro
    Build: 17
""".format(fw=fw)
open(os.path.join(DST, "INFO.txt"), "w", encoding="utf-8").write(info)
out("INFO.txt escrito")

readme = """# SolarDiverter PRO v2.0.0 — build 17

**Data:** 26 November 2026 · **Firmware:** `2.0.0-pro` (build 17) · **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 16)

| Área | Descrição |
|------|-----------|
| FIX — PV com valores absurdos e crescentes | Com a fonte principal em erro, o PV secundário era somado a cada ciclo sem reposição — o `solar_power` crescia indefinidamente (600000+ W). Agora as leituras da fonte principal são repostas a 0 antes de somar o PV secundário. |
| FIX — ID da central GoodWe SEMS | O `sems_plant_id` (GUID de 36 chars) era truncado (buffer de 32 bytes) e não era persistido no `config.json`. Buffer alargado para 48 bytes e persistência corrigida. |
| SPIFFS inalterado | Quem já tem a build 16 instalada **só precisa de atualizar o firmware**. |

## Como atualizar um dispositivo remoto (via DNS/DuckDNS)

1. Enviar **`firmware_pro.bin`** pela UI.
2. Esperar o reboot (~30 s).
3. Se o dispositivo ainda não tiver a UI nova, enviar também o **`spiffs.bin`**.
4. Após o reboot, a UI nova fica instalada.

> ⚠️ **Dispositivos com tabela de partições sem OTA** não aceitam OTA de firmware — nesses casos o firmware só se atualiza por **USB** com o `flash.bat`.

## Conteúdo do pacote

| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| `flash.bat` | Flash completo (erase + tudo) — uso: `flash.bat COM4` | — |
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 17 ({fw} bytes) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB, inalterada da build 16) | `0x310000` |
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
