# Changelog — SolarDiverter v1.1.3-pro

## v1.1.3-pro (Stable) — 26 April 2026

### Bug Fixes
- **SMA WebConnect HTTP**: Driver reescrito para firmwares modernos. O endpoint antigo `/dyn/getDashValues.json` devolve `404` em Sunny Boy/Tripower recentes. Agora usa `/dyn/getValues.json` com lista explícita de OIDs, com fallback automático para o endpoint legacy. Também corrigido parser de valores: aceita ints (`{"val":722}`) e floats — antes rejeitava ints e devolvia 0 W.
  - Detecção automática de SMA Energy Meter / Sunny Home Manager pareado: se OIDs `6100_00543100` (export) e `6100_40463600` (import) responderem, `getGridPower()` passa a devolver a potência líquida da rede; caso contrário fica em modo PV-only (string inverter sem medidor).
  - Username field: `installer` / `istl` / `instalador` → login como Installer; qualquer outro valor (incluindo vazio) → login como User.
- **NVS persistence (CRÍTICO)**: `source.profile_id` (marca/modelo do inversor) agora é gravado e restaurado em NVS. Antes, após reinício, o dropdown da UI mostrava "-- Selecione a marca --" mesmo com a fonte de dados a funcionar.
  - Adicionado `setStr/getStr "src_profile"` em `pro/include/nvs_config.h`.
- **TCP socket leak**: Drivers HTTP (`shelly_http`, `shelly_gen3`, `shelly_3em`, `shelly_pro`, `fronius`, `freeds`, `freepocket`, `easyhan`, `enphase_envoy`, `sma_webconnect`) chamavam `http.end()` mas mantinham o socket aberto em alguns caminhos de erro. Agora todos têm `client.setTimeout(2000)`, `http.setTimeout(2000)` e `client.stop()` em **todos** os caminhos de saída.

### Safety
- **Modo Prioridade Bateria** agora ON por defeito de fábrica (`config.h`, `config_manager.h`, `nvs_config.h`). Evita descarga acidental da bateria em sistemas híbridos no primeiro arranque.

### UI / UX
- **Configuração da fonte**: Campos *Porta* e *Modbus ID* (principal + PV1 + PV2) ocultos por defeito; só aparecem para protocolos Modbus/SunSpec.
- **Modbus Scanner**: Encapsulado em `<details><summary>` — secção colapsada por defeito para reduzir scroll.
- **Aba Sensores**: 5 sub-secções com fundos coloridos (azul/verde/âmbar/lilás) e bordas laterais para separação visual clara.
- **Aba Rede**: 3 blocos coloridos (azul=WiFi, verde=DHCP/IP, âmbar=DNS) seguindo o mesmo padrão.

### Technical
- Bumped: `SOLARDIVERTER_VERSION_PATCH 3`, `SOLARDIVERTER_VERSION "1.1.3-pro"`.
- Build: PlatformIO `espressif32 6.12.0`, ArduinoJson 7.4.2, partição `huge_app.csv`.
- Sem migração necessária — NVS legado continua válido; basta `Save All` para gravar `src_profile`.

### Deployment
- Firmware: `firmware_pro.bin` (1,233,312 bytes)
- SPIFFS: `spiffs.bin` (917,504 bytes)
- Flash via `flash.bat` (Windows) ou PlatformIO

---

## v1.1.2-pro (Stable) — 23 April 2026
Ver [v1.1.2-pro/CHANGELOG.md](../v1.1.2-pro/CHANGELOG.md)

### Highlights
- Multi-Channel PWM nos schedules (1–4)
- SMA WebConnect HTTP authentication completo
- Bugfix persistência `use_temp_sensor` nos schedules
