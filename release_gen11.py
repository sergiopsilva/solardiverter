# -*- coding: utf-8 -*-
"""Gera a release v2.0.0-pro_build11 (min-temp override + lockout por IP + SEMS Cloud)."""
import hashlib, os, shutil, zipfile

SRC = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build8"
DST = r"d:\SolarDiverter_OK_01_06_2026\releases\v2.0.0-pro_build11"
BUILD = r"d:\SolarDiverter_OK_01_06_2026\pro\.pio\build\esp32dev"

log = []
def out(m):
    log.append(m)
    print(m, flush=True)

if os.path.exists(DST):
    shutil.rmtree(DST)
shutil.copytree(SRC, DST)
out("pasta copiada da build8")

bins = {
    "firmware_pro.bin": os.path.join(BUILD, "firmware.bin"),
    "spiffs.bin": os.path.join(BUILD, "spiffs.bin"),
    "bootloader.bin": os.path.join(BUILD, "bootloader.bin"),
    "partitions.bin": os.path.join(BUILD, "partitions.bin"),
    # boot_app0.bin é estático — mantém-se o que já vem copiado da build8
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

Release Date: 2026-11-09
Build: 2.0.0-pro-build11

WHAT'S NEW IN BUILD 11 (vs build 8)
-----------------------------------
- AUTH — lockout POR IP: contadores de falha e lockout passam a ser por IP
  (ate 4 IPs rastreados). Um cliente sem credenciais (bots, browser sem
  cache, scripts) bloqueia-se a si proprio SEM bloquear o dono. Cada
  falha regista o IP de origem nos logs:
  "Failed login attempt 1/3 from 192.168.1.x".
- Mantido: 3 falhas em 5 min -> lockout 25 s; atraso 2 s por falha;
  login valido limpa o contador do IP.

WHAT'S NEW IN BUILD 10 (vs build 9)
-----------------------------------
- MIN-TEMP SOBREPOE-SE A BATERIA (opcao, default ON): nova checkbox
  "Sobrepõe-se às proteções de bateria e agendamentos" na seccao
  Temperatura Minima de Seguranca. Quando ativa, o aquecimento de
  seguranca funciona mesmo com a bateria abaixo do SOC minimo ou em
  descarga (pode gastar bateria para garantir agua quente). A potencia
  maxima contratada (peak shaving) e o corte termico do TRIAC continuam
  SEMPRE protegidos.
- FIX: o aviso "SEGURANCA TEMP. MINIMA ACTIVA" ja nao fica preso a
  mostrar com PWM 0 (flag limpa nos early-returns: BOOST, OFF, data
  timeout, corte termico).
- UI: aviso da seccao de bateria atualizado (6 linguas) para refletir
  o novo comportamento.

WHAT'S NEW IN BUILD 9 (vs build 8)
-----------------------------------
- NOVA FONTE: GoodWe SEMS Portal Cloud (goodwe_sems) — le o inversor
  atraves da nuvem SEMS (mesma API da app), para inversores sem Modbus
  TCP local (ex: serie DNS/DT com modulo WiFi Solar-WiFi). Login v3 +
  fallback SEMS+ (base64/md5); re-login automatico; deteccao de dados
  obsoletos (>15 min) -> falha -> PWM 0 por seguranca. Campos: conta,
  password e ID da central (powerStationId). Poll 30 s; dados renovam
  ao ritmo do inversor (~3-5 min).

FIRMWARE INFO
-------------
Version: 2.0.0 (build 11)
Flash Usage: ~90.3% of 1.50 MB (OTA: 2x 1.5 MB app partitions)
Platform: ESP32 (Espressif32)
Framework: Arduino

SPIFFS INFO
-----------
Size: {fs} bytes (896 KB)
Partition: spiffs (Web UI files only, no config.json)
Inclui: checkbox min-temp override, aviso de bateria atualizado (6
linguas), fonte GoodWe SEMS Cloud, UI do lockout por IP.

FIRST BOOT BEHAVIOR
-------------------
After fresh install (erase_flash + write_flash):
- Device creates WiFi AP: "SolarDiverter-Setup"
- Password: solardiverter
- Access: http://192.168.4.1
- Configure WiFi in Setup tab

CHANGES FROM v1.3.6
--------------------
See CHANGELOG.md (v2.0.0-pro sections — build 1 a 11)
""".format(fs=fs)
open(os.path.join(DST, "INFO.txt"), "w", encoding="utf-8").write(info)
out("INFO.txt escrito")

readme = """# SolarDiverter PRO v2.0.0 — build 11

**Data:** 9 November 2026 · **Firmware:** `2.0.0-pro` (build 11) · **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 8)

| Área | Descrição |
|------|-----------|
| 🔐 Auth por IP | Lockout de auth por IP — um cliente sem credenciais já não bloqueia o dono; logs mostram o IP de quem falha. |
| 🌡️ Min-Temp override | Nova opção (default ON): a temperatura mínima de segurança sobrepõe-se à proteção de bateria (SOC/descarga) e agendamentos. Peak shaving e corte térmico continuam sempre protegidos. |
| ✅ Aviso honesto | O alerta "SEGURANÇA TEMP. MÍNIMA ACTIVA" já não fica preso a mostrar com PWM 0. |
| ☁️ GoodWe SEMS Cloud | Nova fonte: lê inversores GoodWe sem Modbus TCP local através da nuvem SEMS Portal (conta da app). |
| 💬 UI | Aviso da secção de bateria atualizado em 6 línguas. |

## Como ativar o aquecimento por temperatura mínima com bateria

1. UI → **Temperatura** → secção **"Temperatura Mínima de Segurança"**.
2. Ativar "Activar temperatura mínima de segurança" + definir a temperatura.
3. Manter marcada **"Sobrepõe-se às proteções de bateria e agendamentos"** (default ON) — aquece mesmo com bateria baixa/em descarga.
4. O dispositivo tem de estar em modo **AUTO** (em OFF nada atua, por design).

## Como configurar a fonte GoodWe SEMS Cloud

1. UI → **Leitor de Energia** → marca **GoodWe** → modelo **"SEMS Portal Cloud (qualquer série)"**.
2. Preencher conta, palavra-passe e **ID da Central** (app GoodWe → detalhes da central).
3. Os dados renovam ao ritmo do envio do inversor para a nuvem (~3-5 min).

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
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 11 ({fw} bytes) | `0x10000` |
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
            z.write(full, os.path.relpath(full, DST))
out("ZIP criado: %s" % zip_path)

open(r"d:\SolarDiverter_OK_01_06_2026\release_gen11_out.txt", "w", encoding="utf-8").write("\n".join(log))
out("RELEASE OK: %s" % DST)
