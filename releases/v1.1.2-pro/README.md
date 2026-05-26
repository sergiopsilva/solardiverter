# Solar Diverter v1.1.2-pro

## Melhoramentos desta versão:
- ✅ **Bugfix**: Correção da persistência do checkbox "Usar sensor de temperatura" nos schedules
- ✅ **Nova funcionalidade**: Suporte para múltiplos canais PWM nos schedules (1-4)
- ✅ **Integração SMA**: Suporte completo para autenticação WebConnect HTTP (User/password) 
- ✅ **UI**: Campo de porta editável para SMA WebConnect (9080/80)
- ✅ **PRO**: Todas as funcionalidades avançadas ativadas por licença

## Especificações:
- **RAM**: 21.9% (71,660 bytes)
- **Flash**: 42.9% (1,348,161 bytes)
- **Partições**: huge_app.csv (3MB app, 1MB SPIFFS, sem OTA)
- **Ativação**: Licença Ed25519 requerida (via UI ou NVS)

## Funcionalidades PRO exclusivas:
- 🔒 **Ativação por licença**: Sistema Ed25519 via libsodium
- 📊 **Analytics avançados**: Métricas detalhadas de performance  
- ⚙️ **Configurações avançadas**: Parâmetros técnicos expandidos
- 🌐 **Integrações premium**: Protocolos e APIs adicionais
- 📈 **Relatórios**: Históricos e estatísticas avançadas

## Arquivos incluídos:
- `firmware.bin` - Firmware principal (1.35MB)
- `spiffs.bin` - Sistema de ficheiros web (918KB)
- `data/` - Pasta com files comprimidos da interface web PRO

## Instalação:

### Via PlatformIO (na pasta /pro)
```bash
cd pro
# Firmware
platformio run --target upload

# Filesystem  
platformio run --target uploadfs
```

### Via Scripts Windows (Recomendado)
```bash
# Executar flash.bat para instalação completa PRO
flash.bat

# Executar erase.bat apenas para apagar flash
erase.bat
```

### Via esptool manual
```bash
# Apagar flash completo
esptool.exe --chip esp32 --baud 460800 --before default_reset --after hard_reset erase_flash

# Gravar firmware PRO (endereços para huge_app.csv)
esptool.exe --chip esp32 --baud 460800 --before default_reset --after hard_reset write_flash 0x1000 bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 firmware_pro.bin 0x310000 spiffs.bin
```

## Ativação PRO:
1. Obtenha a chave de licença Ed25519
2. Na interface, aceda "Sistema" → "Ativação"
3. Cole a chave de ativação no campo
4. Reinicie o dispositivo após ativação

## Configuração inicial:
1. Conecte à rede WiFi "SolarDiverter_XXXXXX"
2. Aceda a http://192.168.4.1/setup.html  
3. Configure WiFi e parâmetros básicos
4. **Ative a licença PRO** na interface principal
5. Aceda às funcionalidades avançadas desbloqueadas

## Principais funcionalidades:
- **Base**: Todas as funcionalidades da versão LITE
- **PWM Avançado**: Controlo de 4 canais com parâmetros expandidos
- **Schedules PRO**: Lógica avançada e múltiplas condições
- **Sensores expandidos**: Suporte para sensores adicionais
- **Protocolos PRO**: Integrações premium desbloqueadas
- **SMA WebConnect**: Autenticação completa User/password
- **Interface PRO**: UI com funcionalidades avançadas
- **Analytics**: Métricas detalhadas e relatórios

---
**Build**: Apr 23 2026 18:19:10  
**Platform**: ESP32 (espressif32 6.12.0)  
**License**: Ed25519 via libsodium  
**ArduinoJson**: v7.4.2