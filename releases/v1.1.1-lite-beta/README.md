# ☀️ SolarDiverter — V1.1.1-lite-beta

**Desviador inteligente de excedente solar para ESP32**

> 🔓 Firmware livre para uso pessoal. Não pode ser vendido ou redistribuído comercialmente sem autorização do autor.
>
> 🔓 Free firmware for personal use. May not be sold or commercially redistributed without the author's permission.

---

## O que há de novo nesta versão / What's new

- Versão LITE beta — gratuita, um único canal PWM
- Modo Prioridade Bateria ativo por defeito
- Interface Web: versão apresentada como **V1.1.1-lite-beta**
- Suporte a multi-inversores (fase de rede)
- Secção «Multi-Carga» removida da WebUI (exclusivo PRO)
- Bloqueio de campos de agendamento e PWM quando não ativado

---

## Funcionalidades LITE / LITE Features

| Funcionalidade | Detalhe |
|---|---|
| **Canais PWM** | 1 (GPIO 25) |
| **PWM Auto máx.** | 80% ativado / 60% sem ativação |
| **Agendamentos** | 1 (simples, sem janela de temperatura sem ativação) |
| **Sensores DS18B20** | até 2 (triac, termoacumulador) |
| **Peak Shaving** | ✅ |
| **Battery Priority** | ✅ (ativo por defeito) |
| **MQTT** | ✅ |
| **OTA (Web UI)** | ✅ |
| **Multi-inversores** | ✅ |
| **Proteção de fase** | ✅ |
| **Modbus Scanner** | ❌ (apenas PRO) |
| **Modbus Universal JSON** | ❌ (apenas PRO) |
| **Canais PWM multi-carga** | ❌ (apenas PRO) |
| **Partição** | 1.5 MB (com OTA) |
| **Ativação** | Livre (sem chave) |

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
| `firmware_lite.bin` | 0x10000 | Firmware principal LITE |
| `spiffs.bin` | 0x290000 | Ficheiros web (WebUI) |

---

## Primeiros passos / Getting started

1. Liga o ESP32 ao PC via USB
2. Executa `flash.bat COMXX` (Windows) com a porta correta
3. Aguarda o flash completo (~60 segundos)
4. Liga-te ao WiFi `SolarDiverter-Setup` com a senha `12345678`
5. Acede a `http://192.168.4.1` para configurar

---

*SolarDiverter © 2026 Sérgio da Silva — AlternativaIOT*
