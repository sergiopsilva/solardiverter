# ☀️ SolarDiverter — v1.0.3-LITE-BETA

**Intelligent surplus solar energy diverter for ESP32**

> 🔓 Firmware livre para uso pessoal. Não pode ser vendido ou redistribuído comercialmente sem autorização do autor.
>
> 🔓 Free firmware for personal use. May not be sold or commercially redistributed without the author's permission.

---

## O que há de novo / What's new

- Versão LITE beta — funcional e gratuita, sem necessidade de chave de ativação
- 1 canal PWM (GPIO 25) com controlo proporcional ao excedente solar
- 1 agendamento simples (horário fixo)
- Atualização OTA disponível via interface Web
- Proteção térmica TRIAC com corte automático (65°C, configurável)
- Peak Shaving e Battery Priority Mode
- Interface Web completa com dashboard em tempo real
- MQTT para integração domótica (Home Assistant, Node-RED, etc.)

---

## Funcionalidades LITE / LITE Features

| Funcionalidade | Detalhe |
|---|---|
| **Canais PWM** | 1 (GPIO 25) |
| **PWM Auto máx.** | 80% |
| **Agendamentos** | 1 (simples, sem janela de temperatura) |
| **Sensores DS18B20** | até 2 (triac, termoacumulador) |
| **Peak Shaving** | ✅ |
| **Battery Priority** | ✅ |
| **MQTT** | ✅ |
| **OTA (Web UI)** | ✅ |
| **Proteção de fase** | ❌ (apenas na versão PRO) |
| **Modbus Scanner** | ❌ (apenas na versão PRO) |
| **Modbus Universal JSON** | ❌ (apenas na versão PRO) |
| **Partição** | 1.5 MB (com OTA) |
| **Ativação** | Livre (sem chave) |

---

## Como instalar / How to install

### Windows — Flash via USB

1. Transfira todos os ficheiros desta release para uma pasta
2. Ligue o ESP32 ao computador via USB
3. Identifique a porta COM (Gestor de Dispositivos → Portas COM e LPT)
4. Execute na linha de comandos:

```
flash.bat COM4
```

> Substitua `COM4` pela porta correta do seu ESP32.

5. Aguarde 1–2 minutos. O ESP32 reinicia automaticamente.

### Primeira configuração

1. Ligue-se ao WiFi **SolarDiverter-Setup** (sem password)
2. Aceda a `http://192.168.4.1`
3. Configure: WiFi, medidor de energia (Shelly EM), MQTT
4. Guarde e reinicie

### Atualização OTA

A versão LITE suporta atualização via interface Web:

1. Aceda ao SolarDiverter no browser
2. Vá a **Definições → Atualização OTA**
3. Carregue o ficheiro `firmware_lite.bin`
4. Aguarde o reinício automático

### Problemas de ligação?

- Prima e segure **BOOT** no ESP32, depois prima **EN/RST** brevemente
- Se falhar repetidamente: `erase.bat COM4` primeiro, depois `flash.bat COM4`
- Drivers USB: [CH340](https://sparks.gogo.co.nz/ch340.html) · [CP2102](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers)

---

## Ficheiros incluídos / Included files

| Ficheiro | Descrição |
|---|---|
| `firmware_lite.bin` | Firmware LITE v1.0.3 |
| `spiffs.bin` | Interface Web (HTML/CSS/JS comprimido) |
| `bootloader.bin` | Bootloader ESP32 |
| `partitions.bin` | Tabela de partições (1.5 MB com OTA) |
| `boot_app0.bin` | Selector de boot |
| `flash.bat` | Script de flash completo (Windows) |
| `erase.bat` | Apagar flash / reset de fábrica (Windows) |
| `esptool.exe` | Ferramenta de flash (incluída, não requer instalação) |
| `firstboot.flag` | Flag de primeiro arranque |

---

## Hardware suportado

**ESP32-WROOM-32U** com pinout fixo:

| Função | GPIO |
|---|---|
| PWM (carga) | 25 |
| DS18B20 (OneWire) | 2 |
| OLED SDA / SCL / RST | 4 / 15 / 16 |
| Botão | 0 |
| LED Status | 32 |

---

## LITE vs PRO

Precisa de mais funcionalidades? A versão **PRO** oferece:

- 4 canais PWM independentes
- 4 agendamentos com janela de temperatura
- Modbus Scanner com auto-discovery
- Proteção de fase via Shelly 3EM
- Modbus Universal JSON

---

## Licença / License

**Uso pessoal, não comercial.**
Qualquer forma de venda, distribuição comercial ou inclusão em produtos comerciais é expressamente proibida sem autorização prévia por escrito do autor.

**Personal, non-commercial use only.**
Any form of sale, commercial distribution, or inclusion in commercial products is expressly prohibited without prior written authorization from the author.

© 2026 **AlternativaIOT** — Sérgio da Silva
