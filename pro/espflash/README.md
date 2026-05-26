# SolarDiverter PRO - ESP32 Flash Tool

Este pacote contém todos os ficheiros necessários para instalar o firmware PRO no ESP32.

## Windows (Recomendado)

**Não precisa de instalar nada!** Todos os ficheiros necessários estão incluídos.

### Ficheiros Incluídos
- `esptool.exe` - Ferramenta de flash (incluída)
- `bootloader.bin` - Bootloader ESP32
- `partitions.bin` - Tabela de partições (huge_app - 3MB)
- `boot_app0.bin` - Boot application
- `firmware_pro.bin` - Firmware PRO SolarDiverter
- `spiffs.bin` - Sistema de ficheiros web

### Como Instalar

1. **Ligar o ESP32**
   - Ligue o ESP32 ao computador via cabo USB

2. **Identificar a Porta COM**
   - Abra o Gestor de Dispositivos (Win+X → Gestor de Dispositivos)
   - Procure em "Portas (COM e LPT)"
   - Anote a porta (ex: COM4)

3. **Executar o Flash**
   - Duplo-clique em `flash.bat`
   - Ou abra a linha de comandos e execute: `flash.bat COM4`

4. **Aguardar**
   - O processo demora 1-2 minutos
   - O ESP32 reinicia automaticamente

### Problemas de Ligação?
Se aparecer erro, tente:
- Prima e segure o botão **BOOT** no ESP32
- Prima brevemente **EN/RST** (se existir)
- Liberte BOOT quando o flash começar

### Drivers USB
Se a porta não aparecer, instale os drivers:
- CH340: https://sparks.gogo.co.nz/ch340.html
- CP2102: https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers

---

## Linux/Mac

Requisitos: Python 3.x com pip

```bash
pip install esptool
chmod +x flash.sh
./flash.sh /dev/ttyUSB0
```

---

## Após a Instalação

1. Procure nas redes WiFi: **SolarDiverter-Setup**
2. Ligue-se à rede (sem password)
3. Aceda a http://192.168.4.1
4. Configure a rede WiFi e guarde
5. O dispositivo liga-se à sua rede e mostra o IP atribuído

---

## Reset de Fábrica

Para apagar completamente o ESP32:
```
erase.bat COM4
```

Depois execute `flash.bat` novamente para reinstalar.

---

## Versão PRO — v1.0.3

Esta versão inclui:
- Partição huge_app (3MB para firmware)
- Sem OTA (actualização via USB)
- Funcionalidades estendidas

Para a versão standard (com OTA), use a pasta `espflash/` na raiz do projeto.
