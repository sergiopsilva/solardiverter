# SolarDiverter PRO v2.0.0 — build 6

**Data:** 3 October 2026 · **Firmware:** `2.0.0-pro` (build 6) · **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 5)

| Área | Descrição |
|------|-----------|
| 🔓 Bootstrap OTA | `/update` e `/update-spiffs` isentos do header CSRF + permitidos com auth desativada — UIs antigas (pré-v2.0) conseguem atualizar firmware/SPIFFS **remotamente via DNS** sem USB. |
| 🌐 OTA dedicada (build 5) | Mantido: fix do `ota.html` (header CSRF no upload) incluído no SPIFFS. |
| ⚡ Boost→AUTO (build 4) | Mantido: canal preso após Boost corrigido. |
| 🕐 NTP (build 3) | Mantido: relógio já não salta para UTC. |

## Como atualizar um dispositivo v1.3.6 remoto (via DNS/DuckDNS)

1. Abrir a UI antiga do dispositivo e enviar o **`firmware_pro.bin`** (build 6) — a UI antiga funciona porque o firmware antigo ainda não exigia o header.
2. Esperar o reboot (~30 s).
3. Na mesma UI antiga, enviar o **`spiffs.bin`** — a build 6 aceita o POST sem o header CSRF (exceção de bootstrap).
4. Após o reboot, a UI nova fica instalada e tudo normaliza (a UI nova já envia o header em todos os POSTs).

> ⚠️ Nota de segurança: uploads de ficheiro não podem ser forjados cross-site (formulários não preenchem bytes), por isso a isenção é segura. Com **auth ativa** no dispositivo, as credenciais Basic continuam obrigatórias nos uploads.

## Conteúdo do pacote

| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| `flash.bat` | Flash completo (erase + tudo) — uso: `flash.bat COM4` | — |
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 6 (~1.41 MB) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB, sem config.json) — com fix do `ota.html` | `0x310000` |
| `bootloader.bin` / `partitions.bin` / `boot_app0.bin` | Bootloader + tabela de partições OTA | `0x1000` / `0x8000` / `0xe000` |
| `esptool.exe` | Ferramenta de flash (incluída) | — |
| `erase.bat` / `test_connection.bat` | Apagar flash / testar ligação | — |
| `checksums.txt` | Checksums MD5 de todos os bins | — |
| `INFO.txt` / `CHANGELOG.md` / `SECURITY.md` | Informação, histórico e modelo de segurança | — |

## Flash local (USB)

1. Ligar o ESP32 por USB.
2. `flash.bat COM4` (ajustar a porta).
3. Aguardar ~30–60 s; o dispositivo arranca em AP `SolarDiverter-Setup` (password `solardiverter`).
4. Em `http://192.168.4.1` configurar o WiFi e depois ativar a Autenticação Web (recomendado).

## Atualização sem perder config (esptool direto)

```
esptool.exe --chip esp32 --port COM4 --baud 460800 write_flash 0x10000 firmware_pro.bin
esptool.exe --chip esp32 --port COM4 --baud 460800 write_flash 0x310000 spiffs.bin
```
