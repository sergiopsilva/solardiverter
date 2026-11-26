# SolarDiverter PRO v2.0.0 â€” build 16

**Data:** 11 November 2026 Â· **Firmware:** `2.0.0-pro` (build 16) Â· **Plataforma:** ESP32 (Arduino)

## Novidades desta build (vs build 14)

| Ãrea | DescriÃ§Ã£o |
|------|-----------|
| FIX â€” Excedente fantasma (bateria a carregar) | Com a bateria a carregar e a casa a **importar** da rede, o diverter contava o carregamento da bateria como excedente e prendia o PWM a 100%. Corrigido: com importaÃ§Ã£o (>20 W), o excedente Ã© **0** â€” o AUTO nÃ£o aquece. O desvio do carregamento da bateria mantÃ©m-se nos casos corretos (exportaÃ§Ã£o ou equilÃ­brio). |

| Ãrea | DescriÃ§Ã£o |
|------|-----------|
| FIX â€” MQTT robusto | MQTT em **task dedicada** (core 0) + **timeouts de 3 s**: comandos do HA jÃ¡ nÃ£o se perdem nem demoram, o loop principal nunca mais bloqueia (instabilidade/"indisponÃ­vel" resolvidos), boot sem bloqueio e config de broker aplicada em runtime. |
| FIX â€” Update SPIFFS apagava a config | O firmware faz **backup do `/config.json`** antes de gravar a partiÃ§Ã£o SPIFFS e repÃµe-no no fim â€” a config completa sobrevive a atualizaÃ§Ãµes da Web UI por OTA. |
| UI â€” Fonte de Dados com leituras | O bloco mostra as **leituras das duas pinÃ§as** da fonte principal (`Rede: X W Â· PV: Y W`) e os PV secundÃ¡rios identificados como **"PV1 - secundÃ¡rio"** (6 idiomas). |
| Fix â€” fontes PV secundÃ¡rias | Tipo `shelly_http_pv` reconhecido (dispositivos em 1.3.3 falhavam com "Failed to initialize PV source #1"). |

## ConteÃºdo do pacote

| Ficheiro | DescriÃ§Ã£o | EndereÃ§o |
|----------|-----------|----------|
| `flash.bat` | Flash completo (erase + tudo) â€” uso: `flash.bat COM4` | â€” |
| `flash_so_firmware.bat` | **SÃ³ o firmware, sem apagar config/UI** (para 1.3.3-pro) â€” uso: `flash_so_firmware.bat COM4` | â€” |
| `flash_spiffs.bat` | SÃ³ a Web UI (SPIFFS) | `0x310000` |
| `firmware_pro.bin` | Firmware PRO v2.0.0 build 16 (1430224 bytes) | `0x10000` |
| `spiffs.bin` | Web UI (896 KB) | `0x310000` |
| `bootloader.bin` / `partitions.bin` / `boot_app0.bin` | Bootloader + tabela OTA | `0x1000` / `0x8000` / `0xe000` |
| `esptool.exe` | Ferramenta de flash (incluÃ­da) | â€” |
| `checksums.txt` | Checksums MD5 de todos os bins | â€” |
| `INFO.txt` / `CHANGELOG.md` / `SECURITY.md` | InformaÃ§Ã£o, histÃ³rico e seguranÃ§a | â€” |

## Flash local (USB)

1. Ligar o ESP32 por USB.
2. **Novo dispositivo / reconfiguraÃ§Ã£o total:** `flash.bat COM4` (ajustar a porta). O dispositivo arranca em AP `SolarDiverter-Setup` (password `solardiverter`).
3. **Dispositivo jÃ¡ instalado com 1.3.3-pro:** `flash_so_firmware.bat COM4` â€” atualiza sÃ³ o firmware e **preserva WiFi, fontes, canais e MQTT**.
4. Aguardar ~30â€“60 s e verificar no tab **Sistema**: `v2.0.0 (build 16)`.

## AtualizaÃ§Ã£o remota (OTA) â€” dispositivos jÃ¡ em 2.0.0

1. Enviar **`firmware_pro.bin`** pela Web UI.
2. Esperar o reboot (~30 s).
3. Enviar o **`spiffs.bin`**.
4. A config Ã© preservada automaticamente (backup do `/config.json`).

> âš ï¸ **Dispositivos com firmware 1.3.3-pro (build 38)** nÃ£o aceitam OTA de firmware (falha de verificaÃ§Ã£o no handler antigo) â€” nesses casos atualizar por **USB** com o `flash_so_firmware.bat` (nÃ£o apaga nada).

> ðŸ’¾ **Preservar a config num reflash USB**: exportar `/config/export` antes e importar em `/config/import` depois.
