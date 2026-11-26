# -*- coding: utf-8 -*-
"""
Gera a release v2.0.0-pro_build7 a partir da build6:
- copia a pasta anterior (esptool.exe, .bat, SECURITY.md, etc.)
- substitui os bins (firmware_pro.bin, spiffs.bin, bootloader, partitions, boot_app0)
- regenera checksums.txt (MD5 lowercase)
- escreve INFO.txt, README.md e CHANGELOG.md atualizados
"""
import hashlib, os, shutil, zipfile

SRC = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build6"
DST = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build7"
BUILD = r"d:\SolarDiverter_OK_01_06_2026\pro\.pio\build\esp32dev"

log = []
def out(msg):
    log.append(msg)
    print(msg, flush=True)

# 1) copiar pasta anterior
if os.path.exists(DST):
    shutil.rmtree(DST)
shutil.copytree(SRC, DST)
out("pasta copiada: %s" % SRC)

# 2) substituir bins
FRAMEWORK_APP0 = r"C:\Users\Utilizador\.platformio\packages\framework-arduinoespressif32\tools\partitions\boot_app0.bin"
bins = {
    "firmware_pro.bin": os.path.join(BUILD, "firmware.bin"),
    "spiffs.bin": os.path.join(BUILD, "spiffs.bin"),
    "bootloader.bin": os.path.join(BUILD, "bootloader.bin"),
    "partitions.bin": os.path.join(BUILD, "partitions.bin"),
    "boot_app0.bin": os.path.join(BUILD, "boot_app0.bin") if os.path.exists(os.path.join(BUILD, "boot_app0.bin")) else FRAMEWORK_APP0,
}
for name, src in bins.items():
    data = open(src, "rb").read()
    open(os.path.join(DST, name), "wb").write(data)
    out("%s: %d bytes" % (name, len(data)))

# 3) checksums.txt (MD5 lowercase)
lines = []
for name in ["bootloader.bin", "boot_app0.bin", "firmware_pro.bin", "partitions.bin", "spiffs.bin"]:
    md5 = hashlib.md5(open(os.path.join(DST, name), "rb").read()).hexdigest()
    lines.append("%s  %s" % (md5, name))
open(os.path.join(DST, "checksums.txt"), "w", encoding="utf-8").write("\n".join(lines) + "\n")
out("checksums.txt regenerado")

# 4) CHANGELOG.md (root — já tem a entrada build 7)
shutil.copy(r"d:\SolarDiverter_OK_01_06_2026\CHANGELOG.md", os.path.join(DST, "CHANGELOG.md"))
out("CHANGELOG.md copiado (root)")

fw_size = os.path.getsize(os.path.join(DST, "firmware_pro.bin"))
fs_size = os.path.getsize(os.path.join(DST, "spiffs.bin"))

# 5) INFO.txt
info = """========================================
SolarDiverter PRO v2.0.0
========================================

Release Date: 2026-10-13
Build: 2.0.0-pro-build7

WHAT'S NEW IN BUILD 7 (vs build 6)
----------------------------------
- DEYE / SUNSYNK e SOFAR (LSW-3) via logger SOLARMAN — protocolo V5:
  O logger Solarman (porta 8899) NAO fala Modbus TCP puro — usa o
  protocolo proprietario V5 (frames A5...15 com SN do logger, sequencia,
  checksum e Modbus RTU+CRC16 encapsulados). Antes o SolarDiverter
  "ligava" mas nunca recebia leituras; a app Solarman funcionava porque
  implementa o V5.
  Fix: ModbusTcpGenericSource (PRO) ganhou o transporte V5:
    * novos campos na config: use_solarman_v5 + logger_sn
    * UI: seccao "Logger Solarman (protocolo V5)" (aparece nos perfis
      Deye/Sunsynk e Sofar HYD/KTLX)
    * Modbus ID = 1 (endereco do inversor no barramento RS-485 do
      logger); o SN e o do LOGGER (app Solarman / web do logger)
    * valida checksum/sequencia/SN; tolera keep-alives e CRC duplicado
  Mapa de registos confirmado para o SUN-6K-SG05LP1-EU-AM2-P (protocolo
  0x0201, doc oficial Deye V1.19 + VMrenato/homeassistant-deye-tcan485-
  esphome): grid 169, PV1 186, SOC 184, bateria 190, carga 178 —
  identico ao preset existente; so o transporte falhava.
  NOTA: o logger Solarman aceita 1 cliente de cada vez; a app Solarman
  aberta no telemovel pode ocupar a ligacao temporariamente.

NOTA IMPORTANTE — dispositivos com tabela de particoes SEM OTA
-------------------------------------------------------------
O 192.168.1.194 (1.3.3-pro build 38) tem uma tabela de particoes com um
UNICO slot de app (tipo min_spiffs) — o OTA de firmware falha sempre com
500 "Update failed" (confirmado com imagens de 1.4MB e 1.2MB), embora o
OTA de SPIFFS funcione. Nesses dispositivos o firmware SO pode ser
atualizado por USB (flash.bat grava a tabela partitions.bin correta com
2x 1.5MB + SPIFFS 896KB).

SECURITY (mantido do build 6)
-----------------------------
- CSRF: POSTs exigem header X-SolarDiverter: 1 (EXCECAO: /update e
  /update-spiffs, para bootstrap remoto de UIs antigas)
- Rate limiting: 25 req/s, bloqueio 5s
- OTA: com auth ativa, credenciais Basic obrigatorias + MD5 (X-MD5);
  com auth desativada, upload permitido (pre-v2.0)
- Auth: password min. 8 chars, obrigatoria para ativar
- Sanitizacao de input (XSS); segredos mascarados nos logs
- AP de setup WPA2 (password: solardiverter)
- Ver SECURITY.md para o modelo completo

FIRMWARE INFO
-------------
Version: 2.0.0 (build 7)
Flash Usage: ~90.0% of 1.50 MB (OTA: 2x 1.5 MB app partitions)
Platform: ESP32 (Espressif32)
Framework: Arduino

SPIFFS INFO
-----------
Size: {fs} bytes (896 KB)
Partition: spiffs (Web UI files only, no config.json)
Inclui a seccao Solarman V5 e os perfis Deye/Sofar corrigidos.

FIRST BOOT BEHAVIOR
-------------------
After fresh install (erase_flash + write_flash):
- Device creates WiFi AP: "SolarDiverter-Setup"
- Password: solardiverter
- Access: http://192.168.4.1
- Configure WiFi in Setup tab
- Device reboots and connects to your network
- IMPORTANT: enable Web Authentication (System tab) required for OTA

CHANGES FROM v1.3.6
--------------------
See CHANGELOG.md (v2.0.0-pro sections — build 1 a 7)
""".format(fs=fs_size)
open(os.path.join(DST, "INFO.txt"), "w", encoding="utf-8").write(info)
out("INFO.txt escrito")

# 6) README.md
readme = """# SolarDiverter PRO v2.0.0 — build 7

**Data:** 13 October 2026 · **Firmware:** `2.0.0-pro` (build 7) · **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 6)

| Área | Descrição |
|------|-----------|
| 📡 Solarman V5 | Deye/Sunsynk e Sofar (LSW-3) via logger Solarman **funcionam** — transporte V5 implementado no Modbus genérico (antes ligava mas não lia nada). Novo campo **SN do LOGGER** na UI. |
| 🔆 Perfis Deye | Mapa confirmado no SUN-6K-SG05LP1-EU-AM2-P (V1.19/0x0201): grid 169, PV1 186, SOC 184, bateria 190, carga 178. |
| 🔓 Bootstrap OTA (build 6) | Mantido: `/update` e `/update-spiffs` isentos do header CSRF + permitidos com auth desativada. |
| ⚡ Boost→AUTO (build 4) | Mantido: canal preso após Boost corrigido. |
| 🕐 NTP (build 3) | Mantido: relógio já não salta para UTC. |

## Como configurar um inversor Deye/Sunsynk (logger Solarman)

1. UI → **Leitor de Energia** → marca **Deye / Sunsynk** → modelo (Híbrido 1F para o SUN-6K-SG05LP1-EU-AM2-P).
2. IP do **logger** (ver no router) + porta **8899**.
3. Na secção **"Logger Solarman (protocolo V5)"**: preencher o **SN do LOGGER** (app Solarman → informação do dispositivo, ou http://IP-do-logger com admin/admin).
4. **Modbus ID = 1** (endereço do inversor). Guardar.

> ⚠️ O logger aceita 1 cliente TCP de cada vez — fechar a app Solarman no telemóvel se a ligação for interrompida.

## Como atualizar um dispositivo v1.3.6 remoto (via DNS/DuckDNS)

1. Abrir a UI antiga do dispositivo e enviar o **`firmware_pro.bin`** (build 7) — a UI antiga funciona porque o firmware antigo ainda não exigia o header.
2. Esperar o reboot (~30 s).
3. Na mesma UI antiga, enviar o **`spiffs.bin`** — a build 7 aceita o POST sem o header CSRF (exceção de bootstrap).
4. Após o reboot, a UI nova fica instalada e tudo normaliza.

> ⚠️ **Dispositivos com tabela de partições sem OTA** (ex.: 192.168.1.194, 1.3.3-pro build 38) **não aceitam OTA de firmware** — o POST devolve `500 Update failed` mesmo com imagens pequenas (o SPIFFS atualiza na mesma). Nesses casos o firmware só se atualiza por **USB** com o `flash.bat` (que grava a tabela de partições OTA correta).

## Conteúdo do pacote

| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| `flash.bat` | Flash completo (erase + tudo) — uso: `flash.bat COM4` | — |
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 7 ({fw} bytes) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB, sem config.json) — com secção Solarman V5 | `0x310000` |
| `bootloader.bin` / `partitions.bin` / `boot_app0.bin` | Bootloader + tabela de partições OTA | `0x1000` / `0x8000` / `0xe000` |
| `esptool.exe` | Ferramenta de flash (incluída) | — |
| `erase.bat` / `test_connection.bat` | Apagar flash / testar ligação | — |
| `checksums.txt` | Checksums MD5 de todos os bins | — |
| `INFO.txt` / `CHANGELOG.md` / `SECURITY.md` | Informação, histórico e modelo de segurança | — |

## Flash local (USB)

1. Ligar o ESP32 por USB.
2. `flash.bat COM4` (ajustar a porta).
3. Aguardar ~30–60 s; o dispositivo arranca em AP `SolarDiverter-Setup` (password `solardiverter`).

> 💾 **Preservar a config num reflash USB**: exportar `/config/export` antes e importar em `/config/import` depois (WiFi sobrevive no NVS, mas o config.json do SPIFFS é apagado pelo erase).
""".format(fw=fw_size)
open(os.path.join(DST, "README.md"), "w", encoding="utf-8").write(readme)
out("README.md escrito")

open(r"d:\SolarDiverter_OK_01_06_2026\release_gen7_out.txt", "w", encoding="utf-8").write("\n".join(log))
out("RELEASE OK: %s" % DST)
