# ☀️ SolarDiverter PRO — V1.1.1-pro-beta

**Desviador inteligente de excedente solar para ESP32 — Versão PRO**

> ⚠️ Esta versão requer chave de ativação PRO. Sem ativação, funciona como LITE.
>
> ⚠️ This version requires a PRO activation key. Without activation it operates as LITE.

---

## O que há de novo nesta versão / What's new

- Versão PRO alinhada com LITE em **V1.1.1**
- Modo Prioridade Bateria ativo por defeito
- Interface Web: versão apresentada como **V1.1.1-pro-beta**
- Suporte completo a 4 canais PWM multi-carga com desfasamento de fase
- Scanner Modbus e perfis universais JSON
- Agendamentos avançados com janela de temperatura

---

## Funcionalidades PRO / PRO Features

| Funcionalidade | Detalhe |
|---|---|
| **Canais PWM** | até 4 (GPIO 25, 26, 33, 5) |
| **Desfasamento de fase** | ✅ automático |
| **Agendamentos** | até 4 (com janela de temperatura) |
| **Sensores DS18B20** | até 4 |
| **Peak Shaving** | ✅ |
| **Battery Priority** | ✅ (ativo por defeito) |
| **MQTT** | ✅ |
| **OTA (Web UI)** | ✅ |
| **Multi-inversores** | ✅ |
| **Proteção de fase** | ✅ |
| **Modbus Scanner** | ✅ |
| **Modbus Universal JSON** | ✅ |
| **Partição** | 1.5 MB (com OTA) |
| **Ativação** | Chave PRO obrigatória |

---

## Como fazer flash / How to flash

### Método automático (Windows)
```
flash.bat COM10
```
Substitua `COM10` pela porta onde o ESP32 está ligado.

### Ficheiros incluídos
| Ficheiro | Offset | Descrição |
|---|---|---|
| `bootloader.bin` | 0x1000 | Bootloader ESP32 |
| `partitions.bin` | 0x8000 | Tabela de partições |
| `boot_app0.bin` | 0xe000 | OTA data |
| `firmware_pro.bin` | 0x10000 | Firmware principal PRO |
| `spiffs.bin` | 0x290000 | Ficheiros web (WebUI PRO) |

---

## Primeiros passos / Getting started

1. Liga o ESP32 ao PC via USB
2. Executa `flash.bat COMXX` (Windows) com a porta correta
3. Aguarda o flash completo (~60 segundos)
4. Liga-te ao WiFi `SolarDiverter-Setup` com a senha `12345678`
5. Acede a `http://192.168.4.1` para configurar
6. Introduz a chave de ativação PRO no separador «Sobre»

---

*SolarDiverter © 2026 Sérgio da Silva — AlternativaIOT*
