# SolarDiverter PRO v1.2.0-pro

**Release Date**: 29 April 2026
**Status**: Stable

## ✨ Novidade Principal — Cascata Multi-Canal

Distribuição automática do excedente solar por **até 4 cargas em sequência**.
Quando o canal 1 atinge o limiar de transbordo (90% default), o excedente
passa para o canal 2, depois 3 e 4. Histerese de 80% evita oscilação.

**Configurável 100% via Web UI** (aba *Canais PWM*):
- Toggle global `cascade_enabled` (off por defeito → compatível com v1.1.x)
- Ordem de cascata por canal (1–4)
- Por-canal: nome, potência nominal (W), duty máx, limiar ON %, limiar OFF %

Veja `CHANGELOG.md` para detalhes completos.

## Instalação

1. Ligue o ESP32 por USB.
2. Execute `flash.bat` (Windows) — ele detecta a porta COM automaticamente.
3. (Opcional) Execute `erase.bat` se quiser apagar configuração anterior.

## Ficheiros

| Ficheiro          | Tamanho | Descrição                      |
|-------------------|---------|--------------------------------|
| firmware_pro.bin  | ~1.2 MB | Firmware PRO v1.2.0            |
| spiffs.bin        | 896 KB  | Web UI + i18n (6 idiomas)      |
| bootloader.bin    | 17 KB   | Bootloader ESP32               |
| partitions.bin    | 3 KB    | Tabela de partições huge_app   |
| boot_app0.bin     | 8 KB    | OTA boot helper                |

## Migração de v1.1.x

Configuração existente preservada. Cascata vem **desligada por defeito**
para garantir compatibilidade. Active manualmente em *Canais PWM →
Cascata multi-canal*.
