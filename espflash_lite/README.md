# SolarDiverter LITE - Flash Distribution

## Conteúdo
- `flash.bat` — Flash completo (firmware + SPIFFS + partições)
- `erase.bat` — Apagar flash do ESP32
- `firmware_lite.bin` — Firmware LITE
- `spiffs.bin` — SPIFFS com ficheiros web
- `bootloader.bin`, `partitions.bin`, `boot_app0.bin` — Componentes de sistema
- `esptool.exe` — Ferramenta de flash

## Utilização
1. Ligue o ESP32 via USB
2. Execute `flash.bat COM10` (substitua COM10 pela porta correcta)
3. Aceda a http://192.168.4.1 para configurar o WiFi

## Versão LITE — v1.0.3
- PWM Auto limitado a 80%
- PWM Manual até 100%
- 2 sondas de temperatura (triac + termoacumulador)
- 1 agendamento simples
- Dashboard básico
- OTA update suportado
- Todas as protecções de segurança activas
