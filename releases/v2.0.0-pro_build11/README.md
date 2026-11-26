# SolarDiverter PRO v2.0.0 — build 11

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
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 11 (1427296 bytes) | `0x10000` |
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
