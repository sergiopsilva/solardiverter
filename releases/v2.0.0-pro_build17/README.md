# SolarDiverter PRO v2.0.0 — build 17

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
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 17 (1432064 bytes) | `0x10000` |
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
