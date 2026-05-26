# Solar Diverter v1.1.3-pro

## Melhoramentos desta versão:
- 🐛 **Bugfix crítico**: Marca/Modelo do inversor agora persistem corretamente após reinício (NVS)
- 🐛 **Bugfix**: Eliminação de leak de sockets TCP nos drivers HTTP (Shelly, Fronius, FreeDS, Enphase, etc.) — timeouts e `client.stop()` em todos os caminhos
- ✅ **Segurança**: Modo *Prioridade Bateria* agora ativo por defeito de fábrica
- ✅ **UI**: Campos *Porta* e *Modbus ID* ocultos para fontes não-Modbus (Shelly, etc.)
- ✅ **UI**: Modbus Scanner colapsável (`<details>`) — secção mais limpa
- ✅ **UI**: Separação visual com blocos coloridos nas abas *Sensores* (azul/verde/âmbar/lilás) e *Rede* (azul/verde/âmbar)

## Especificações:
- **RAM**: ~21.9% (compatível com v1.1.2)
- **Flash**: ~42.9% (1,232,576 bytes)
- **Partições**: huge_app.csv (3MB app, 1MB SPIFFS, sem OTA)
- **Ativação**: Licença Ed25519 requerida (via UI ou NVS)

## Funcionalidades PRO:
- 🔒 **Ativação por licença**: Sistema Ed25519 via libsodium
- 📊 **Multi-canal PWM**: até 4 canais independentes
- 🔌 **27+ integrações** de fontes de energia (Shelly, Fronius, GoodWe, Huawei, SMA, etc.)
- 📈 **Schedules + Tarifário** horário (bi/tri-horário)

## Arquivos incluídos:
- `firmware_pro.bin` — Firmware principal
- `spiffs.bin` — Sistema de ficheiros web
- `bootloader.bin`, `partitions.bin`, `boot_app0.bin` — Suporte ESP32
- `data/` — Pasta com ficheiros web comprimidos (gzip)
- `flash.bat` — Script Windows para gravar tudo
- `erase.bat` — Apagar flash
- `esptool.exe` — Utilitário Espressif

## Instalação rápida (Windows):
```bash
flash.bat
```
Insira a porta COM (ex: COM4) e aguarde.

## Instalação via PlatformIO:
```bash
cd pro
platformio run --target upload
platformio run --target uploadfs
```

## Atualização a partir da v1.1.2:
- Pode atualizar mantendo as configurações (NVS preservado).
- Após boot, faça `Save All` na UI para que o novo campo `profile_id` em NVS seja gravado.
- Reinicie e confirme que a Marca/Modelo do inversor permanecem selecionados.
