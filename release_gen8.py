# -*- coding: utf-8 -*-
"""Gera a release v2.0.0-pro_build8 (fix FS dos sliders do Boost) a partir da build7."""
import hashlib, os, shutil

SRC = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build7"
DST = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build8"
BUILD = r"d:\SolarDiverter_OK_01_06_2026\pro\.pio\build\esp32dev"

log = []
def out(m):
    log.append(m)
    print(m, flush=True)

if os.path.exists(DST):
    shutil.rmtree(DST)
shutil.copytree(SRC, DST)
out("pasta copiada da build7")

bins = {
    "firmware_pro.bin": os.path.join(BUILD, "firmware.bin"),
    "spiffs.bin": os.path.join(BUILD, "spiffs.bin"),
    "bootloader.bin": os.path.join(BUILD, "bootloader.bin"),
    "partitions.bin": os.path.join(BUILD, "partitions.bin"),
    "boot_app0.bin": os.path.join(BUILD, "boot_app0.bin") if os.path.exists(os.path.join(BUILD, "boot_app0.bin")) else r"C:\Users\Utilizador\.platformio\packages\framework-arduinoespressif32\tools\partitions\boot_app0.bin",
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
out("CHANGELOG.md copiado")

fw = os.path.getsize(os.path.join(DST, "firmware_pro.bin"))
fs = os.path.getsize(os.path.join(DST, "spiffs.bin"))

info = """========================================
SolarDiverter PRO v2.0.0
========================================

Release Date: 2026-10-19
Build: 2.0.0-pro-build8

WHAT'S NEW IN BUILD 8 (vs build 7)
----------------------------------
- FIX (UI): sliders do Boost (nivel % e duracao) eram sobrescritos pelo
  polling de estado a cada ~2 s — parecia que nao "assumiam" o valor
  arrastado. Agora a UI so sincroniza os sliders quando o valor do
  dispositivo muda de facto.
- Firmware recompilado com BUILD_NUMBER 8 (codigo identico ao build 7).
  SPIFFS regenerado com o fix.
- QA completo executado (build 7, dispositivo 192.168.1.140):
  modos OFF/AUTO/MANUAL persistem entre reinicios; Boost ativa/cancela
  corretamente; canais PWM seguem o duty em todas as transicoes;
  CSRF/secrets/JSON da UI OK.

WHAT'S NEW IN BUILD 7 (vs build 6)
----------------------------------
- DEYE / SUNSYNK e SOFAR (LSW-3) via logger SOLARMAN — protocolo V5:
  transporte V5 implementado no Modbus generico (antes ligava mas nao
  lia). Novos campos: use_solarman_v5 + logger_sn (SN do LOGGER, nao do
  inversor). Modbus ID = 1. Perfis Deye com transport solarman_v5.
  Mapa confirmado para o SUN-6K-SG05LP1-EU-AM2-P (V1.19/0x0201):
  grid 169, PV1 186, SOC 184, bateria 190, carga 178.

NOTA IMPORTANTE — dispositivos com tabela de particoes SEM OTA
-------------------------------------------------------------
O 192.168.1.194 (1.3.3-pro build 38) tem tabela com um UNICO slot de app
(min_spiffs) — OTA de firmware falha sempre com 500 "Update failed"
(mesmo com imagens pequenas); OTA de SPIFFS funciona. Nesses dispositivos
o firmware SO se atualiza por USB (flash.bat grava a tabela partitions.bin
correta: 2x 1.5MB + SPIFFS 896KB).

SECURITY (mantido do build 6)
-----------------------------
- CSRF: POSTs exigem header X-SolarDiverter: 1 (EXCECAO: /update e
  /update-spiffs)
- Rate limiting: 25 req/s, bloqueio 5s
- OTA: com auth ativa, credenciais Basic obrigatorias + MD5 (X-MD5)
- Auth: password min. 8 chars, obrigatoria para ativar
- AP de setup WPA2 (password: solardiverter)
- Ver SECURITY.md

FIRMWARE INFO
-------------
Version: 2.0.0 (build 8)
Flash Usage: ~90.0% of 1.50 MB (OTA: 2x 1.5 MB app partitions)
Platform: ESP32 (Espressif32)
Framework: Arduino

SPIFFS INFO
-----------
Size: {fs} bytes (896 KB)
Partition: spiffs (Web UI files only, no config.json)
Inclui o fix dos sliders do Boost e a seccao Solarman V5.

FIRST BOOT BEHAVIOR
-------------------
After fresh install (erase_flash + write_flash):
- Device creates WiFi AP: "SolarDiverter-Setup"
- Password: solardiverter
- Access: http://192.168.4.1
- Configure WiFi in Setup tab

CHANGES FROM v1.3.6
--------------------
See CHANGELOG.md (v2.0.0-pro sections — build 1 a 8)
""".format(fs=fs)
open(os.path.join(DST, "INFO.txt"), "w", encoding="utf-8").write(info)
out("INFO.txt escrito")

readme = """# SolarDiverter PRO v2.0.0 — build 8

**Data:** 19 October 2026 · **Firmware:** `2.0.0-pro` (build 8) · **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 7)

| Área | Descrição |
|------|-----------|
| 🎚️ Sliders Boost | FIX: os sliders (nível % e duração) já não são pisados pelo polling — o valor arrastado mantém-se até carregar em "Activar". |
| 📡 Solarman V5 (build 7) | Mantido: Deye/Sunsynk e Sofar via logger Solarman funcionam; campo SN do LOGGER na UI. |
| 🔆 Perfis Deye (build 7) | Mantido: mapa confirmado no SUN-6K-SG05LP1-EU-AM2-P (grid 169, PV1 186, SOC 184, bateria 190, carga 178). |

## Como configurar um inversor Deye/Sunsynk (logger Solarman)

1. UI → **Leitor de Energia** → marca **Deye / Sunsynk** → modelo **Híbrido 1F** (SUN-6K-SG05LP1-EU-AM2-P).
2. IP do **logger** + porta **8899**.
3. Secção **"Logger Solarman (protocolo V5)"**: preencher o **SN do LOGGER** (app Solarman → informação do dispositivo, ou http://IP-do-logger com admin/admin).
4. **Modbus ID = 1**. Guardar.

> ⚠️ O logger aceita 1 cliente TCP de cada vez — fechar a app Solarman no telemóvel se a ligação for interrompida.

## Como atualizar um dispositivo v1.3.6+ remoto (via DNS/DuckDNS)

1. Enviar **`firmware_pro.bin`** pela UI antiga (ou nova).
2. Esperar o reboot (~30 s).
3. Enviar o **`spiffs.bin`**.
4. Após o reboot, a UI nova fica instalada.

> ⚠️ **Dispositivos com tabela de partições sem OTA** (ex.: 192.168.1.194, 1.3.3-pro build 38) **não aceitam OTA de firmware** — o POST devolve `500 Update failed`. Nesses casos o firmware só se atualiza por **USB** com o `flash.bat`.

## Conteúdo do pacote

| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| `flash.bat` | Flash completo (erase + tudo) — uso: `flash.bat COM4` | — |
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 8 ({fw} bytes) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB) — fix sliders Boost + secção Solarman V5 | `0x310000` |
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

open(r"d:\SolarDiverter_OK_01_06_2026\release_gen8_out.txt", "w", encoding="utf-8").write("\n".join(log))
out("RELEASE OK: %s" % DST)
