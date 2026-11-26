## SolarDiverter LITE v1.1.2

### Perfis de Inversores Confirmados
- **Shelly EM Gen3** — Confirmado OK, marcado como testado
- **Victron Cerbo GX / Venus GX / Ekrano GX** — Confirmado OK, marcado como testado
- **Onofre HAN** — Consolidado no grupo "Porta HAN Contador Inteligente" (com EasyHAN)

### Bug Fixes
- **Schedules**: Corrigido checkbox "Usar sensor temp." que revertia após guardar
- **SPIFFS persistence**: Campos `use_temp_sensor` e `channel_id` persistem corretamente

### Funcionalidades
- **Multi-Channel PWM**: Seletor de canal (1-4) por schedule individual
- **SMA WebConnect HTTP**: Autenticacao completa, porta configuravel (9080/80)
- **UI**: Canal 1 oculto na seccao "Canais PWM Adicionais (2-4)"

### Como Atualizar via OTA
1. Tab **Sistema** > Seccao **Atualizacoes OTA**
2. Enviar `firmware_lite.bin` e aguardar 30-60s
3. (Opcional) Enviar `spiffs.bin` para atualizar a interface

### SHA256
```
BF9437B000A797E7569783ABB6DAF88F16BB04D106446218E8678F9B4D34ED40  spiffs.bin
9F1B8B0982A86D50B7D5CE6C698FD0B7214D3D1D9F3FB8C9187538062D25EBE3  firmware_lite.bin
```
