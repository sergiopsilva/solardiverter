# SolarDiverter PRO v2.0.0 — build 7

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
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 7 (1415632 bytes) | `0x10000` |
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
