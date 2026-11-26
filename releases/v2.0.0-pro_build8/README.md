# SolarDiverter PRO v2.0.0 — build 8

**Data:** 19 October 2026 · **Firmware:** `2.0.0-pro` (build 8) · **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 7)

| Área | Descrição |
|------|-----------|
| 🎚️ Sliders Boost | FIX: os sliders (nível % e duração) já não são pisados pelo polling — o valor arrastado mantém-se até carregar em "Activar". |
| 📡 Solarman V5 (build 7) | Mantido: Deye/Sunsynk e Sofar via logger Solarman funcionam; campo SN do LOGGER na UI. |
| 🔆 Perfis Deye (build 7) | Mantido: mapa confirmado no SUN-6K-SG05LP1-EU-AM2-P (grid 169, PV1 186, SOC 184, bateria 190, carga 178). |

## Como configurar um inversor Deye/Sunsynk (logger Solarman)

1. UI → **Leitor de Energia** → marca **Deye / Sunsynk** → modelo **Híbrido 1F** (SUN-6K-SG05LP1-EU-AM2-P).
2. IP do **logger** + porta **8899**.
3. Secção **"Logger Solarman (protocolo V5)"**: preencher o **SN do LOGGER** (app Solarman → informação do dispositivo, ou http://IP-do-logger com admin/admin).
4. **Modbus ID = 1**. Guardar.

> ⚠️ O logger aceita 1 cliente TCP de cada vez — fechar a app Solarman no telemóvel se a ligação for interrompida.

## Como atualizar um dispositivo v1.3.6+ remoto (via DNS/DuckDNS)

1. Enviar **`firmware_pro.bin`** pela UI antiga (ou nova).
2. Esperar o reboot (~30 s).
3. Enviar o **`spiffs.bin`**.
4. Após o reboot, a UI nova fica instalada.

> ⚠️ **Dispositivos com tabela de partições sem OTA** (ex.: 192.168.1.194, 1.3.3-pro build 38) **não aceitam OTA de firmware** — o POST devolve `500 Update failed`. Nesses casos o firmware só se atualiza por **USB** com o `flash.bat`.

## Conteúdo do pacote

| Ficheiro | Descrição | Endereço |
|----------|-----------|----------|
| `flash.bat` | Flash completo (erase + tudo) — uso: `flash.bat COM4` | — |
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 8 (1415632 bytes) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB) — fix sliders Boost + secção Solarman V5 | `0x310000` |
| `bootloader.bin` / `partitions.bin` / `boot_app0.bin` | Bootloader + tabela OTA | `0x1000` / `0x8000` / `0xe000` |
| `esptool.exe` | Ferramenta de flash (incluída) | — |
| `checksums.txt` | Checksums MD5 de todos os bins | — |
| `INFO.txt` / `CHANGELOG.md` / `SECURITY.md` | Informação, histórico e segurança | — |

## Flash local (USB)

1. Ligar o ESP32 por USB.
2. `flash.bat COM4` (ajustar a porta).
3. Aguardar ~30–60 s; o dispositivo arranca em AP `SolarDiverter-Setup` (password `solardiverter`).

> 💾 **Preservar a config num reflash USB**: exportar `/config/export` antes e importar em `/config/import` depois.
