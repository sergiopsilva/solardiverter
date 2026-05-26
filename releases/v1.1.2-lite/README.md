# Solar Diverter v1.1.2-lite

## Melhoramentos desta versão:
- ✅ **Bugfix**: Correção da persistência do checkbox "Usar sensor de temperatura" nos schedules
- ✅ **Nova funcionalidade**: Suporte para múltiplos canais PWM nos schedules (1-4)
- ✅ **Integração SMA**: Suporte completo para autenticação WebConnect HTTP (User/password) 
- ✅ **UI**: Campo de porta editável para SMA WebConnect (9080/80)

## Especificações:
- **RAM**: 19.2% (62,928 bytes)
- **Flash**: 95.8% (1,256,001 bytes) 
- **Partições**: Default ESP32 (1.3MB app, 1.4MB SPIFFS, OTA disponível)
- **Compressão**: LTO ativado para máxima otimização

## Arquivos incluídos:
- `firmware.bin` - Firmware principal (1.26MB)
- `spiffs.bin` - Sistema de ficheiros web (1.44MB)
- `data/` - Pasta com files comprimidos da interface web

## Instalação:

### Via PlatformIO
```bash
# Firmware
platformio run --target upload

# Filesystem  
platformio run --target uploadfs
```

### Via Scripts Windows (Recomendado)
```bash
# Executar flash.bat para instalação completa
flash.bat

# Executar erase.bat apenas para apagar flash
erase.bat
```

### Via esptool manual
```bash
# Apagar flash completo
esptool.exe --chip esp32 --baud 460800 --before default_reset --after hard_reset erase_flash

# Gravar firmware
esptool.exe --chip esp32 --baud 460800 --before default_reset --after hard_reset write_flash 0x1000 bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 firmware_lite.bin 0x310000 spiffs.bin
```

## Configuração inicial:
1. Conecte à rede WiFi "SolarDiverter_XXXXXX"
2. Aceda a http://192.168.4.1/setup.html
3. Configure WiFi e parâmetros básicos
4. Aceda à interface principal via IP atribuído

## Principais funcionalidades:
- Controlo PWM de 4 canais independentes (GPIO 25, 26, 33, 5)
- Schedules com seleção de canal específico
- Sensores DS18B20 para temperatura água/ambiente  
- Suporte MQTT, HTTP, Modbus RTU/TCP
- Integração SMA WebConnect com autenticação
- Interface web responsiva com i18n

---
**Build**: Apr 23 2026 18:19:10  
**Platform**: ESP32 (espressif32 6.12.0)  
**ArduinoJson**: v7.4.2