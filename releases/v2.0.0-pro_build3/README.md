# SolarDiverter PRO v2.0.0 — build 3

**Data:** 28 September 2026 · **Firmware:** `2.0.0-pro` (build 3) · **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 2)

| Área | Descrição |
|------|-----------|
| 🕐 NTP/Timezone | **BUG corrigido**: o re-sync NTP a cada 24h repunha o fuso horário para UTC (interno do core arduino-esp32) — o relógio "desconfigurava" ~24h após o boot. Agora usa `configTzTime()` e `g_config.timezone` (PRO e LITE). |

Nota: as horas dos gráficos de histórico usam o fuso do **browser** do cliente; podem divergir do relógio do dispositivo se o PC estiver noutro fuso.

## Conteúdo do pacote

| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| `flash.bat` | Flash completo (erase + tudo) — uso: `flash.bat COM4` | — |
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 3 (~1.41 MB) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB, sem config.json) — inalterado do build 2 | `0x310000` |
| `bootloader.bin` / `partitions.bin` / `boot_app0.bin` | Bootloader + tabela de partições OTA | `0x1000` / `0x8000` / `0xe000` |
| `esptool.exe` | Ferramenta de flash (incluída) | — |
| `erase.bat` / `test_connection.bat` | Apagar flash / testar ligação | — |
| `checksums.txt` | Checksums MD5 de todos os bins | — |
| `INFO.txt` / `CHANGELOG.md` / `SECURITY.md` | Informação, histórico e modelo de segurança | — |

## Flash

1. Ligar o ESP32 por USB.
2. `flash.bat COM4` (ajustar a porta).
3. Aguardar ~30–60 s; o dispositivo arranca em AP `SolarDiverter-Setup` (password `solardiverter`).
4. Em `http://192.168.4.1` configurar o WiFi e depois ativar a Autenticação Web (necessária para OTA).

> ⚠️ `flash.bat` apaga toda a flash (inclui config). Para atualizar **sem perder a configuração**, usar OTA na Web UI ou gravar apenas `firmware_pro.bin` em `0x10000` e `spiffs.bin` em `0x310000` com `esptool.exe write_flash`.

## Atualização sem perder config (esptool direto)

```
esptool.exe --chip esp32 --port COM4 --baud 460800 write_flash 0x10000 firmware_pro.bin
esptool.exe --chip esp32 --port COM4 --baud 460800 write_flash 0x310000 spiffs.bin
```
