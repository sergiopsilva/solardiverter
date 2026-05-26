# SolarDiverter PRO v1.3.2 - Correção SMA WebConnect

## Novidades desta Versão

### Correção Crítica - Driver SMA WebConnect HTTP
Esta versão corrige problemas graves no driver SMA que afectavam inversores com firmware moderno (Sunny Boy 2.5/3.6 e Tripower):

- **Endpoint moderno**: Usa `/dyn/getAllOnlValues.json` (firmware recente)
- **Fallback inteligente**: Suporta firmware antigo sem quebrar compatibilidade
- **Inversor a dormir**: Null power à noite já não marca como "offline"
- **POST simplificado**: Body `{"destDev":[]}` compatível com todos os endpoints

### Conteúdo do Pacote

| Ficheiro | Tamanho | Descrição | Endereço |
|----------|---------|-----------|----------|
| `flash.bat` | - | Script de flash completo | - |
| `flash_factory_reset.bat` | - | Flash com reset total garantido | - |
| `erase.bat` | - | Apagar flash do ESP32 | - |
| `force_reset.bat` | - | Forçar reset do ESP32 | - |
| `test_connection.bat` | - | Testar conexão ao ESP32 | - |
| `check_firmware.bat` | - | Verificar firmware instalado | - |
| `esptool.exe` | 6.3 MB | Ferramenta de flash | - |
| `bootloader.bin` | 17 KB | Bootloader ESP32 | 0x1000 |
| `partitions.bin` | 3 KB | Tabela de partições OTA | 0x8000 |
| `boot_app0.bin` | 8 KB | Boot app selector | 0xe000 |
| `firmware_pro.bin` | 1.18 MB | Firmware PRO v1.3.2 | 0x10000 |
| `spiffs.bin` | 896 KB | Interface Web | 0x310000 |
| `firstboot.flag` | - | Flag de primeira inicialização | - |
| `checksums.txt` | - | SHA256 de todos os binários | - |
| `INFO.txt` | - | Estatísticas de build | - |
| `CHANGELOG.md` | - | Histórico de versões | - |

## Atualização OTA (Recomendado)

**Se já tem v1.3.0-OTA ou superior instalado**, pode atualizar sem cabo USB:

### Via Web UI

1. Aceda ao dispositivo via navegador (ex: `http://192.168.1.86`)
2. Tab **Sistema** → Secção **"Atualizações OTA"**
3. Escolha `firmware_pro.bin`
4. Clique em **"Enviar Firmware"**
5. Aguarde 30-60 segundos
6. Dispositivo reinicia automaticamente

**Nota**: Não precisa atualizar o SPIFFS, a interface web não mudou.

### Via cURL

```bash
curl -X POST -F "file=@firmware_pro.bin" http://192.168.1.86/update
```

## Instalação Inicial (USB)

### Se for primeira instalação OU vem de v1.2.0 ou anterior:

#### 1. Preparar o ESP32
- Ligue o ESP32 ao PC via cabo USB
- Drivers: [CH340](https://sparks.gogo.co.nz/ch340.html) ou [CP2102](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers)

#### 2. Identificar a Porta COM
1. **Gestor de Dispositivos** (`Win+X`)
2. **Portas (COM e LPT)**
3. Anote a porta (ex: **COM4**)

#### 3. Executar Flash

```batch
flash.bat COM4
```

O script `flash.bat` faz **flash completo**:
1. **Apaga TODA a flash** (4MB incluindo NVS/configs WiFi)
2. **Flash de todos os binários de uma vez**: bootloader, partitions, boot_app0, firmware, SPIFFS
3. ESP32 reinicia automaticamente
4. Dispositivo **deve** criar AP WiFi como primeira vez

**Alternativa**: `flash_factory_reset.bat COM4` (mesmo comportamento, nome mais descritivo)

Processo: ~60 segundos

#### 4. Configuração WiFi
1. ESP32 cria AP `SolarDiverter-XXXXXX`
2. Conecte (senha: `12345678`)
3. Aceda `http://192.168.4.1`
4. Configure WiFi no tab **Rede**

## Verificação da Correção SMA

Após atualizar:

1. Aceda à interface web
2. Tab **Configuração** → **Fontes de Energia**
3. Seleccione **"SMA WebConnect HTTP"**
4. Configure:
   - **IP**: endereço local do inversor (ex: 192.168.1.108)
   - **Porta**: 80
   - **Password**: password do user group "istl"
   - **Device ID**: deixar vazio (usa primeiro dispositivo)

5. **Guardar** e aguardar 10 segundos
6. Tab **Dashboard** → verificar:
   - **Status SMA**: Online (verde)
   - **Potência PV**: valor correcto (ou 0W à noite)
   - **Não deve mostrar "erro" à noite**

## Troubleshooting

### Scripts de Diagnóstico Incluídos

#### `test_connection.bat COM4`
Verifica se o ESP32 está conectado e acessível:
- Identifica o chip (ESP32-D0WDQ6)
- Mostra o tamanho da flash (4MB)
- Exibe o endereço MAC

**Quando usar**: Antes de qualquer flash, para confirmar que o dispositivo está conectado.

#### `check_firmware.bat COM4`
Verifica informações da flash e mostra como consultar a versão do firmware em execução.

**Quando usar**: Após flash, para confirmar que está na v1.3.2.

#### `force_reset.bat COM4`
Força um reset de hardware do ESP32 via RTS pin.

**Quando usar**: 
- Após flash bem-sucedido mas ESP32 não reiniciou automaticamente
- Para recarregar firmware sem fazer novo flash
- Se o dispositivo ficou preso ou não responde

#### `flash_factory_reset.bat COM4`
Alias para `flash.bat` - mesmo comportamento.

**Quando usar**: Nome mais descritivo que deixa claro que faz reset total.

**O que faz**: Chama `flash.bat` internamente (erase + write_flash com todos os binários).

### Problemas Comuns

#### Flash completa mas ESP32 mantém firmware antigo
**Sintoma**: Flash termina sem erros, mas versão na Web UI continua antiga (não é v1.3.2).

**Causa**: Problema raro de hardware ou driver USB.

**Solução**:
1. Tente novamente:
   ```batch
   flash.bat COM4
   ```

2. Se persistir, use baud rate mais baixo:
   - Edite `flash.bat` 
   - Troque todas as ocorrências de `921600` por `115200`
   - Execute novamente

3. Último recurso - flash manual via esptool direto:
   ```batch
   esptool.exe --chip esp32 --port COM4 --baud 115200 erase_flash
   esptool.exe --chip esp32 --port COM4 --baud 115200 write_flash 0x1000 bootloader.bin
   esptool.exe --chip esp32 --port COM4 --baud 115200 write_flash 0x8000 partitions.bin 0xe000 boot_app0.bin
   esptool.exe --chip esp32 --port COM4 --baud 115200 write_flash 0x10000 firmware_pro.bin 0x310000 spiffs.bin
   ```

Após flash bem-sucedido, o ESP32 **deve**:
- Criar WiFi AP: `SolarDiverter-XXXXXX` (password: `12345678`)
- Estar acessível em: `http://192.168.4.1`
- Pedir configuração WiFi (porque NVS foi apagada)

Se **ainda** mantiver configs antigas após v verificar AP WiFi criado, há problema de hardware.

#### Flash completa mas ESP32 não reinicia
**Solução**:
```batch
force_reset.bat COM4
```

#### Erro "Serial port COM4 not found"
**Soluções**:
1. Verificar porta no Gestor de Dispositivos
2. Fechar Serial Monitor se estiver aberto
3. Reinstalar drivers CH340/CP2102
4. Tentar outro cabo USB

#### Erro "Failed to connect to ESP32"
**Soluções**:
1. Pressionar e manter botão **BOOT/IO0** durante conexão
2. Reduzir baud rate: editar script e mudar `921600` para `115200`
3. Verificar cabo USB (alguns só carregam, não transmitem dados)

## Notas Técnicas

### Endpoints SMA (ordem de tentativa)
1. `/dyn/getAllOnlValues.json` - Firmware moderno (confirmado)
2. `/dyn/getValues.json` - Tripower antigo
3. `/dyn/getDashValues.json` - Legacy público

### Modbus TCP SMA
O Modbus TCP do SMA continua **bloqueado externamente** (portas 502/503/1502/4502 fechadas).
Para acesso remoto, **usar HTTP WebConnect**.

### Estatísticas de Build
- **Firmware**: 1,242,917 bytes (79.0% de 1.5 MB)
- **SPIFFS**: 917,504 bytes (896 KB)
- **RAM**: 80,548 bytes (24.6% de 327,680)

## Suporte

- **GitHub Issues**: [github.com/alternativaiot/solardiverter/issues](https://github.com/alternativaiot/solardiverter/issues)
- **Email**: suporte@alternativaiot.com

---

**Copyright © 2026 Sérgio da Silva - AlternativaIOT**
