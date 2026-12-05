# SolarDiverter PRO v2.0.0 — build 18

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
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 18 (1432096 bytes) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB) | `0x310000` |
| `bootloader.bin` / `partitions.bin` / `boot_app0.bin` | Bootloader + tabela OTA | — |
| `esptool.exe` | Ferramenta de flash | — |
| `checksums.txt` | Checksums MD5 | — |

## Flash local (USB)

1. Ligar o ESP32 por USB.
2. `flash.bat COM4`.
3. Aguardar ~30–60 s; AP `SolarDiverter-Setup` (password `solardiverter`).

> 💾 **Preservar a config num reflash USB**: exportar `/config/export` antes e importar em `/config/import` depois.
