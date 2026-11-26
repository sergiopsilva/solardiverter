# SolarDiverter PRO v1.3.3

## Build 41 (2026-08-19)

Firmware for ESP32 with PRO features enabled (4-channel PWM, cascade, OTA).

### Quick Start

1. Connect ESP32 via USB
2. Run `flash.bat COMXX` (replace COMXX with your COM port)
3. After flash, connect to WiFi AP "SolarDiverter-Setup"
4. Open http://192.168.4.1 and configure WiFi

### Files

| File | Description |
|------|-------------|
| firmware_pro.bin | Main firmware (~1.34 MB) |
| spiffs.bin | Web UI files (896 KB) |
| bootloader.bin | ESP32 bootloader |
| boot_app0.bin | Boot application image |
| partitions.bin | OTA partition table |
| flash.bat | Full flash script |
| erase.bat | Erase flash only |
| test_connection.bat | Test ESP32 connection |
| esptool.exe | Flash tool (no Python needed) |
| checksums.txt | SHA256 checksums |
| CHANGELOG.md | Detailed changes |
| INFO.txt | Release info |
