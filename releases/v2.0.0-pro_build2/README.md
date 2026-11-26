# SolarDiverter PRO v2.0.0 — build 2

**Data:** 10 September 2026 · **Firmware:** `2.0.0-pro` (build 2) · **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 1)

| Área | Descrição |
|------|-----------|
| ⏱️ Agendamentos | Com "Libertar canal para AUTO quando T ≥ máx" ativo, ao atingir `temp_max` o AUTO aproveita o excedente solar **ainda dentro do horário**; se a temperatura descer (`temp_max − 0.5 °C`), o schedule retoma o controlo na janela. |
| 🌐 WebUI/API | `use_auto_on_tmax` passou a ser lido/escrito pelo backend (GET/POST `/config`) — antes a checkbox não tinha efeito real. |
| 🔆 Deye/Sunsynk | Presets corrigidos e validados contra fontes externas: híbrido 1F com bateria (reg 190), **novo preset 3F SG04LP3** (mapa próprio) e string G03 (reg 80/82, escala 0.1). UI aplica agora `scale_factor` do perfil. |
| 📄 Templates | Modbus Universal: correção "Daily Energy" (108) e novo `modbus_deye_sg04lp3.json`. |

Segurança do build 1 mantida: CSRF (`X-SolarDiverter`), rate limit (25 req/s), OTA autenticado com MD5, sanitização de input e segredos mascarados. Ver `SECURITY.md`.

## Conteúdo do pacote

| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| `flash.bat` | Flash completo (erase + tudo) — uso: `flash.bat COM4` | — |
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 2 (~1.41 MB) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB, sem config.json) | `0x310000` |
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
