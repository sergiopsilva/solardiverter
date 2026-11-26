# Solar Diverter v1.1.3-lite

## Melhoramentos desta versão:
- ✅ **Bugfix**: Shelly Pro 3EM — variante EM1 (`em1:0/1/2.act_power`) suportada; auto-deteção de formato EM e EM1
- ✅ **Bugfix**: Shelly Pro 3EM / 3EM — `.is<float>()` falso negativo corrigido (`!isNull()` + `as<float>()`)
- ✅ **Bugfix**: Polling Shelly 3 000 ms → 20 000 ms; backoff 60 s após 3 falhas
- ✅ **Bugfix**: `consecutive_failures_` nunca incrementado — backoff agora funciona
- ✅ **Nova funcionalidade**: Medidor de Carga Externo — Shelly Plug/1PM (Gen1/Gen2/Gen3) em série; badge REAL no diagrama de fluxo de energia

## Especificações:
- **RAM**: 19.3% (63,264 bytes)
- **Flash**: 96.2% (1,260,321 bytes)
- **Partições**: Default ESP32 (1.3MB app, 1.4MB SPIFFS, OTA disponível)
- **Compressão**: LTO ativado para máxima otimização

## Arquivos incluídos:
- `firmware_lite.bin` - Firmware principal (1.26MB)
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
**Build**: Jun 1 2026  
**Platform**: ESP32 (espressif32 6.12.0)  
**ArduinoJson**: v7.4.2