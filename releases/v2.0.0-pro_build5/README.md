# SolarDiverter PRO v2.0.0 — build 5

**Data:** 3 October 2026 · **Firmware:** `2.0.0-pro` (build 5) · **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 4)

| Área | Descrição |
|------|-----------|
| 🌐 OTA dedicada | **FIX**: `ota.html` não enviava o header CSRF `X-SolarDiverter: 1` — o firmware rejeitava o upload com "Security header missing". Corrigido + SPIFFS regenerado. Firmware recompilado (build 5, código idêntico ao build 4). |
| ⚡ Boost→AUTO (build 4) | Mantido: canal preso após Boost corrigido (cura no boot, persistência dos restauros, boost 0% ignorado). |
| 🕐 NTP (build 3) | Mantido: re-sync NTP usa `configTzTime()` — relógio já não salta para UTC. |

## Conteúdo do pacote

| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| `flash.bat` | Flash completo (erase + tudo) — uso: `flash.bat COM4` | — |
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 5 (~1.41 MB) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB, sem config.json) — com fix do `ota.html` | `0x310000` |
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

> 💡 **Atualização OTA (remota)**: para clientes já em v2.0.x, enviar o `firmware_pro.bin` pela aba **Sistema → Firmware (OTA)** da WebUI. O `spiffs.bin` também pode ir por OTA pela UI principal (que já envia o header CSRF). A config é preservada. Após atualizar, reiniciar o dispositivo (a cura de boot do build 4 atua).
