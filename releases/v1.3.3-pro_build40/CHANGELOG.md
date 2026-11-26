========================================
SolarDiverter PRO v1.3.3
========================================

Release Date: 2026-07-04
Build: 1.3.3-pro-build40

FIRMWARE INFO
-------------
Version: 1.3.3
Size: 1 401 856 bytes (~1.34 MB)
Flash Usage: ~88.7% of 1.57 MB
Platform: ESP32 (Espressif32)
Framework: Arduino

SPIFFS INFO
-----------
Size: 917 504 bytes (896 KB)
Partition: 0x310000 - 0x3F0000
Contents: Web UI files ONLY (no config.json)

FIRST BOOT BEHAVIOR
-------------------
After fresh install (erase_flash + write_flash):
- Device creates WiFi AP: "SolarDiverter-Setup"
- Password: none (open network) or "12345678" (check WiFiManager)
- Access: http://192.168.4.1
- Configure WiFi in Setup tab
- Device reboots and connects to your network

CHANGES IN build40 (2026-07-04)
--------------------------------
- FIX: Sonda DS18B20 não detetada nos GPIO 18/19/23 — adicionado pinMode(INPUT_PULLUP) antes de OneWire::begin() em setOneWirePin() e init()
- FIX: Pino OneWire selecionado na WebUI não era guardado após reboot — sensors.one_wire_pin agora é sempre enviado no POST, independentemente dos IDs de sensor
- NEW: Alteração do pino OneWire tem efeito imediato (sem reboot)

CHANGES FROM v1.3.2
-------------------
- Fix: Diverter power display now consistent with Nominal Load Power config
- Web UI: Rated load synced automatically to PWM channels on save
- Fix: Temperature band (per-channel) now only activates in the configured mode (manual_band→MANUAL, auto_band→AUTO)
- Fix: MANUAL TempBand LOW global was computed but never applied — now forces PWM ON when temp < min in MANUAL mode
- Fix: Per-channel temperature band is now a pure thermostat (ON below bmin, OFF above bmax, no extra hysteresis)
- Fix: Schedule active protects against per-channel band force-ON override (thermal cutoff still applies)
- Fix: Per-channel band OFF state no longer overrides temp_min safety floor (ch_min_force respected)

CHANGES IN build37 (2026-06-01)
--------------------------------
- FIX: i18n literal keys (boost) corrected in ES/FR/DE/IT
- FIX: Race condition on initial WebUI load
- FIX: Shelly polling 1000ms→20000ms (WebUI loads instantly)
- FIX: Channel 1 did not start after reboot; OFF button sometimes ignored by scheduler
- FIX: WebUI polling 500ms→2000ms (no timeouts, no console errors)
- NEW: Universal proportional algorithm with adaptive thresholds based on % of rated_load_w
- FIX: AUTO starts without requiring OFF→AUTO cycle
- FIX: Inverter dropdown correct after reboot

CHANGES IN build38 (2026-06-03)
--------------------------------
- FIX: getPvPower() em todos os sources em pv_mode agora usa fabsf() — valores PV negativos (exportação) são tratados como positivos
- FIX: ShellyPmMiniGen3Source, Shelly3EMHttpSource, ShellyProHttpSource: produção PV retornava 0 para apower negativo em vez do valor absoluto
- FIX: Fontes PV secundárias (PV1/PV2) agora agregam corretamente ao PV da fonte principal no Energy Flow

CHANGES IN build23 (2026-06-01)
--------------------------------
- NEW: Medidor de Carga Real (PRO) — Shelly Plug/1PM Gen1/Gen2/Gen3 em serie com a resistencia
  para medicao real de potencia consumida, substituindo estimativa PWM.
  Deteccao automatica da geracao (Gen2/3: /rpc/Shelly.GetStatus; Gen1: /status).
  Autenticacao HTTP Basic opcional. Fallback automatico para estimativa PWM se sem resposta >5s.
  Flag load_power_from_meter exposta em GET /api/status.
  UI completa no separador Medidores. Persistencia em SPIFFS.
