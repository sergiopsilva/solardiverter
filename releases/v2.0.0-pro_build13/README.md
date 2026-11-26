# SolarDiverter PRO v2.0.0 — build 13

**Data:** 10 November 2026 · **Firmware:** `2.0.0-pro` (build 13) · **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 12)

| Área | Descrição |
|------|-----------|
| FIX — Boost não memorizava (reboot/corte rápido) | MQTT (`boost_power`, `boost_duration`, `boost`) e `/api/boost` agora gravam o `config.json` **imediatamente**. Antes a gravação acontecia 30 s depois — um reboot ou corte de energia nessa janela descartava as alterações e o Boost voltava ao estado anterior (80% / 60 min na primeira utilização). |
| SPIFFS inalterado | Quem já tem a build 12 instalada **só precisa de atualizar o firmware**. |

## Novidades da build 12 (vs build 11)

| Área | Descrição |
|------|-----------|
| FIX — Boost Power persistida | A potência do Boost definida (slider da UI ou `boost_power` no HA) já não volta a 80% após reboot — persistida no `config.json` e restaurada no arranque. |
| UI | Os sliders do painel Boost gravam o valor mal mudam — não é preciso ativar o Boost para guardar. |

## Como atualizar um dispositivo remoto (via DNS/DuckDNS)

1. Enviar **`firmware_pro.bin`** pela UI.
2. Esperar o reboot (~30 s).
3. Se o dispositivo ainda não tiver a UI da build 12, enviar também o **`spiffs.bin`**.
4. Após o reboot, a UI nova fica instalada.

> ⚠️ **Dispositivos com tabela de partições sem OTA** não aceitam OTA de firmware — nesses casos o firmware só se atualiza por **USB** com o `flash.bat`.

## Conteúdo do pacote

| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| `flash.bat` | Flash completo (erase + tudo) — uso: `flash.bat COM4` | — |
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 13 (1427744 bytes) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB, inalterada da build 12) | `0x310000` |
| `bootloader.bin` / `partitions.bin` / `boot_app0.bin` | Bootloader + tabela OTA | `0x1000` / `0x8000` / `0xe000` |
| `esptool.exe` | Ferramenta de flash (incluída) | — |
| `checksums.txt` | Checksums MD5 de todos os bins | — |
| `INFO.txt` / `CHANGELOG.md` / `SECURITY.md` | Informação, histórico e segurança | — |

## Flash local (USB)

1. Ligar o ESP32 por USB.
2. `flash.bat COM4` (ajustar a porta).
3. Aguardar ~30–60 s; o dispositivo arranca em AP `SolarDiverter-Setup` (password `solardiverter`).

> 💾 **Preservar a config num reflash USB**: exportar `/config/export` antes e importar em `/config/import` depois.
