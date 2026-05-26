# ☀️ SolarDiverter — v1.0.3-PRO-BETA

**Intelligent surplus solar energy diverter for ESP32**

> 🔓 Firmware livre para uso pessoal. Não pode ser vendido ou redistribuído comercialmente sem autorização do autor.
>
> 🔓 Free firmware for personal use. May not be sold or commercially redistributed without the author's permission.

> ⚠️ **Versão PRO** — destinada a utilizadores avançados. Requer **chave de ativação** (baseada no Chip ID do ESP32) para desbloquear todas as funcionalidades. Sem ativação, o firmware opera em modo limitado. Contactos na webui do firmware.
>
> ⚠️ **PRO version** — intended for advanced users. Requires an **activation key** (based on the ESP32 Chip ID) to unlock all features. Without activation, the firmware runs in limited mode.

---

## O que há de novo / What's new

- Versão PRO beta com todas as funcionalidades ativas (requer ativação)
- 4 canais PWM independentes (GPIO 25, 26, 33, 5)
- 4 agendamentos com janela de temperatura
- Modbus Scanner com auto-discovery
- Modbus Universal JSON (perfis de inversores configuráveis)
- Proteção de fase via Shelly 3EM
- Proteção térmica TRIAC com corte automático (65°C, configurável)
- Peak Shaving e Battery Priority Mode
- Interface Web completa com dashboard em tempo real
- MQTT para integração domótica (Home Assistant, Node-RED, etc.)

---

## Funcionalidades PRO / PRO Features

| Funcionalidade | Detalhe |
|---|---|
| **Canais PWM** | 4 independentes (GPIO 25, 26, 33, 5) |
| **PWM Auto máx.** | 100% |
| **Agendamentos** | 4 com janela de temperatura |
| **Sensores DS18B20** | até 4 (triac, termoacumulador, ambiente, extra) |
| **Peak Shaving** | ✅ |
| **Battery Priority** | ✅ |
| **MQTT** | ✅ |
| **Proteção de fase** | ✅ (Shelly 3EM) |
| **Modbus Scanner** | ✅ (auto-discovery) |
| **Modbus Universal JSON** | ✅ |
| **Partição** | huge_app (3 MB) |
| **OTA** | ❌ (flash via USB) |
| **Ativação** | Requer chave (Chip ID) |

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
3. Configure: WiFi, medidor de energia (Shelly EM / 3EM / Modbus), MQTT
4. Guarde e reinicie

### Problemas de ligação?

- Prima e segure **BOOT** no ESP32, depois prima **EN/RST** brevemente
- Se falhar repetidamente: `erase.bat COM4` primeiro, depois `flash.bat COM4`
- Drivers USB: [CH340](https://sparks.gogo.co.nz/ch340.html) · [CP2102](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers)

---

## Ficheiros incluídos / Included files

| Ficheiro | Descrição |
|---|---|
| `firmware_pro.bin` | Firmware PRO v1.0.3 |
| `spiffs.bin` | Interface Web (HTML/CSS/JS comprimido) |
| `bootloader.bin` | Bootloader ESP32 |
| `partitions.bin` | Tabela de partições (huge_app 3 MB) |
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
| PWM (carga) | 25, 26, 33, 5 |
| DS18B20 (OneWire) | 2 |
| OLED SDA / SCL / RST | 4 / 15 / 16 |
| Botão | 0 |
| 
| Modbus TX / RX | 17 / 16 |

---

## Licença / License

**Uso pessoal, não comercial.**
Qualquer forma de venda, distribuição comercial ou inclusão em produtos comerciais é expressamente proibida sem autorização prévia por escrito do autor.

**Personal, non-commercial use only.**
Any form of sale, commercial distribution, or inclusion in commercial products is expressly prohibited without prior written authorization from the author.

© 2026 **AlternativaIOT** — Sérgio da Silva
