# 🚀 SolarDiverter PRO v1.3.0-OTA - Distribuição Flash

## ⚡ Novidades desta Versão

### 🔥 **SUPORTE OTA (Over-The-Air Updates)**
Esta versão inclui suporte completo para atualizações remotas via WiFi!

- ✅ **Atualizar Firmware** sem cabo USB
- ✅ **Atualizar Interface Web** sem cabo USB
- ✅ **Dual OTA Partitions** - segurança em caso de falha
- ✅ **Upload via Web UI** - interface integrada no tab Sistema

### 📦 Conteúdo do Pacote

| Ficheiro | Tamanho | Descrição | Endereço |
|----------|---------|-----------|----------|
| `flash.bat` | - | Script de flash completo | - |
| `erase.bat` | - | Apagar flash do ESP32 | - |
| `esptool.exe` | 6.3 MB | Ferramenta de flash | - |
| `bootloader.bin` | 17 KB | Bootloader ESP32 | 0x1000 |
| `partitions.bin` | 3 KB | Tabela de partições OTA | 0x8000 |
| `boot_app0.bin` | 8 KB | Boot app selector | 0xe000 |
| `firmware_pro.bin` | 1.2 MB | Firmware PRO v1.3.0 | 0x10000 |
| `spiffs.bin` | 896 KB | Interface Web + dados | 0x310000 |
| `firstboot.flag` | - | Flag de primeira inicialização | - |

### 🗺️ Mapa de Partições OTA

```
┌─────────────────────────────────────────────────────────┐
│ NVS (Config)         │ 0x9000   │ 24 KB               │
├─────────────────────────────────────────────────────────┤
│ OTA Data             │ 0xd000   │ 8 KB                │
├─────────────────────────────────────────────────────────┤
│ factory (app0) ✓     │ 0x10000  │ 1.5 MB (atual)      │
├─────────────────────────────────────────────────────────┤
│ ota_0 (app1)         │ 0x190000 │ 1.5 MB (backup)     │
├─────────────────────────────────────────────────────────┤
│ SPIFFS               │ 0x310000 │ 896 KB              │
└─────────────────────────────────────────────────────────┘
```

**Ping-Pong OTA**: O dispositivo alterna entre `factory` e `ota_0` a cada atualização, garantindo que sempre existe uma versão funcional.

## 🔧 Instalação Inicial (Primeira Vez)

### 1️⃣ **Preparar o ESP32**
- Ligue o ESP32 ao PC via cabo USB
- Certifique-se que os drivers estão instalados:
  - **CH340**: [Download](https://sparks.gogo.co.nz/ch340.html)
  - **CP2102**: [Download](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers)

### 2️⃣ **Identificar a Porta COM**
1. Abra o **Gestor de Dispositivos** (`Win+X` → Gestor de Dispositivos)
2. Expanda **Portas (COM e LPT)**
3. Procure o ESP32 (ex: "USB-SERIAL CH340" ou "Silicon Labs CP210x")
4. Anote o número da porta (ex: **COM4**)

### 3️⃣ **Executar o Flash**
Abra o Prompt de Comandos nesta pasta e execute:
```batch
flash.bat COM4
```
(Substitua `COM4` pela sua porta)

O processo demora **~60 segundos** e faz:
1. Apagar flash anterior
2. Instalar bootloader
3. Instalar partições OTA
4. Instalar firmware v1.3.0
5. Instalar interface web

### 4️⃣ **Configuração WiFi**
Após o flash:
1. O ESP32 cria um **Access Point** chamado `SolarDiverter-XXXXXX`
2. Conecte-se a essa rede WiFi (senha: `12345678`)
3. Aceda a **http://192.168.4.1**
4. Configure a sua rede WiFi no tab **Rede**
5. O dispositivo reinicia e conecta à sua rede

## 🌐 Atualizações OTA (Sem Cabo USB)

### Via Web UI (Recomendado) ✅

1. Aceda ao dispositivo via navegador (ex: `http://192.168.1.86`)
2. Navegue até o tab **Sistema**
3. Secção **"🚀 Atualizações OTA"**:
   - **Firmware**: Escolha `firmware.bin` da nova versão
   - **SPIFFS**: Escolha `spiffs.bin` da nova versão
4. Clique em **"Enviar Firmware"** ou **"Enviar SPIFFS"**
5. Aguarde 30-60 segundos (barra de progresso)
6. O dispositivo reinicia automaticamente

### Via cURL (Avançado)

```bash
# Atualizar firmware
curl -X POST -F "file=@firmware_pro.bin" http://192.168.1.86/update

# Atualizar SPIFFS
curl -X POST -F "file=@spiffs.bin" http://192.168.1.86/update-spiffs
```

### Via PlatformIO (Desenvolvimento)

```bash
# Primeiro upload (via USB)
platformio run --target upload --target uploadfs

# Uploads seguintes (via OTA)
platformio run --target upload --upload-port 192.168.1.86
```

## ⚠️ Avisos Importantes

### ⚡ Durante a Atualização OTA:
- ❌ **NÃO desligue** o dispositivo
- ❌ **NÃO reinicie** o dispositivo
- ❌ **NÃO desconecte** do WiFi
- ⏱️ Aguarde 30-60 segundos

### 🔒 Em Caso de Falha OTA:
Se a atualização OTA falhar:
1. O dispositivo tenta reverter para a versão anterior
2. Se não conseguir, usa `flash.bat COM4` via USB
3. Todos os dados de configuração (NVS) são preservados

### 💾 Backup de Configuração:
Antes de atualizar, recomendamos:
1. Tab **Sistema** → Secção **"Backup e Restauro"**
2. Clique em **"Exportar Configuração"**
3. Guarde o ficheiro `.json`
4. Após atualização, pode **"Importar Configuração"**

## 📊 Especificações Técnicas PRO

### Hardware
- **Chip**: ESP32-D0WD-V3 (240 MHz, Dual Core)
- **Flash**: 4 MB
- **RAM**: 320 KB
- **Partições OTA**: 2x 1.5 MB (factory + ota_0)

### Firmware
- **Versão**: v1.3.0-pro-ota
- **Tamanho**: 1.24 MB (78% de 1.5 MB)
- **Framework**: Arduino ESP32 v3.x
- **PlatformIO**: espressif32 @ 6.12.0

### Funcionalidades PRO
- ✅ **4 Canais PWM** independentes (GPIO 25, 26, 33, 5)
- ✅ **PWM até 100%** em modo AUTO
- ✅ **4 Sondas DS18B20** (água, triac, ambiente, extra)
- ✅ **4 Agendamentos** com janelas de temperatura
- ✅ **Modbus Scanner** com auto-discovery
- ✅ **Perfis Universais** (Deye, Growatt, Sofar, Solis, etc.)
- ✅ **Proteção de Fase** (Shelly 3EM)
- ✅ **Tarifários** Bi-Horário/Tri-Horário
- ✅ **MQTT** completo (Home Assistant, Domoticz)
- ✅ **Web UI** multi-idioma (PT, EN, ES, FR, DE, IT)
- ✅ **OTA Updates** via WiFi

### Limites
- **Firmware Max**: 1.5 MB por partição
- **SPIFFS Max**: 896 KB (suficiente após compressão)
- **Configuração**: NVS 24 KB (preservada em OTA)

## 🆘 Troubleshooting

### Problema: "Porta COM não encontrada"
**Solução**: Instale os drivers USB (CH340 ou CP2102)

### Problema: "Flash falhou no meio"
**Solução**:
1. Tente baud rate mais baixo: edite `flash.bat`, mude `921600` para `460800`
2. Use cabo USB de melhor qualidade
3. Desconecte periféricos do ESP32

### Problema: "OTA falhou - sem espaço"
**Solução**: O firmware excedeu 1.5 MB. Use flash via USB.

### Problema: "Dispositivo não arranca após OTA"
**Solução**:
1. Pressione botão RESET do ESP32
2. Se não funcionar, use `flash.bat` via USB

### Problema: "Não consigo aceder à interface"
**Solução**:
1. Verifique IP do dispositivo no router
2. Use http://solardiverter.local (mDNS)
3. Se ainda não funcionar, conecte ao AP `SolarDiverter-XXXXXX`

## 📞 Suporte

- **Documentação**: `README.md`, `OTA_GUIDE.md` na raiz do projeto
- **Changelog**: Veja `CHANGELOG.md` para histórico de versões
- **Issues**: Reporte bugs no repositório GitHub

## 📜 Licença

**Uso Pessoal e Privado APENAS**

Este firmware é fornecido exclusivamente para uso pessoal e privado. Qualquer forma de utilização comercial, direta ou indireta — incluindo reprodução, redistribuição, modificação, integração em produtos ou serviços, ou qualquer outra forma de exploração económica — é **expressamente proibida** sem autorização prévia por escrito do autor.

---

**Copyright © 2026 Sérgio da Silva - AlternativaIOT**

**Versão**: v1.3.0-pro-ota  
**Build**: May 2026  
**Compilador**: PlatformIO + Arduino ESP32 v3.x
