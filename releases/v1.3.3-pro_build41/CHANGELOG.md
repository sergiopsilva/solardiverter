# SolarDiverter PRO v1.3.3 - Build 41

**Release Date:** 2026-08-19

## Changes in Build 41

### Bug Fix: Excedente solar com temp. maxima atingida (use_auto_on_tmax)

**Problema:** Quando um agendamento com `use_auto_on_tmax=true` atingia a
temperatura maxima, a banda de temperatura por canal (`auto_band`/`manual_band`)
forcava `max_duty` ou `0`, anulando o duty calculado pelo modo AUTO com base
no excedente solar real. Isto impedia o aproveitamento do excedente.

**Correcao:** Em `applyDutyAll()`, quando o schedule liberta o canal para AUTO
(`schedule_heating_=false`), a banda de temperatura por canal ja NAO sobrescreve
o duty. O cascade/AUTO controla o duty com base no excedente solar real.
O cutoff de seguranca (`t >= bmax -> duty=0`) mantem-se ativo.

### Bug Fix: schedule_active_ inconsistente (Lite)

**Problema:** Na versao Lite, `g_system_state.schedule_active` mostrava `true`
mesmo quando o schedule tinha libertado o canal para AUTO (use_auto_on_tmax).
Havia tambem codigo morto (atribuicao dupla).

**Correcao:** Removido codigo morto. `g_system_state.schedule_active` agora
reflete o estado efetivo de `schedule_active_`.

## Flash Instructions

1. Descompactar todos os ficheiros para uma pasta
2. Ligar ESP32 via USB
3. Executar `flash.bat COMXX` (substituir COMXX pela porta correta)
4. Aguardar ~30-60 segundos
5. ESP32 reinicia em modo AP: "SolarDiverter-Setup"
6. Aceder http://192.168.4.1 e configurar WiFi

## Checksums (SHA256)

Ver ficheiro `checksums.txt`.
