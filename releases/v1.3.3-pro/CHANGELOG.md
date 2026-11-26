# Changelog - SolarDiverter PRO

---

## v1.3.3-pro - 3 June 2026 (build 38)

### Bug Fixes - Secondary PV Sources

- **Secondary PV sources not appearing in Energy Flow**: secondary PV reader values (PV1/PV2) were replacing the main source PV instead of being added to it. Fixed: `solar_production_w += pv_sum` instead of `= pv_sum`.
- **`getPvPower()` returning 0 for negative values in PV mode**: Shelly devices report production/export as negative power (CT oriented for export). All sources in `pv_mode` now use `fabsf()` -- sign is ignored: `ShellyPmMiniGen3Source`, `Shelly3EMHttpSource`, `ShellyProHttpSource`.
- **Secondary PV source overwriting main source with 0 W at boot**: `ShellyHttpSource` did not override `getLastUpdateMs()` -- the base class returned `millis()`, making the source always appear fresh before the first poll. Fixed with explicit `last_update_ms_` tracking (initialised to 0; `lu==0` means not fresh).
- **New type `shelly_http_pv`**: Shelly EM Gen1 as a dedicated PV meter -- uses channel 0 (first CT) as solar production instead of channel 1. Available in the Model dropdown as "Shelly EM (Gen1) - PV Source".

---

## v1.3.3-pro - 1 June 2026 (build 38)

### New Features

- **Shelly PM Mini Gen3**: native support for the Shelly PM Mini Gen3 single-phase meter and its PV variant. Endpoint `/rpc/PM1.GetStatus?id=0`, field `apower`. Available as "Shelly PM Mini Gen3" and "Shelly PM Mini Gen3 - PV Source".

### Bug Fixes

- **Shelly Pro 3EM Gen2/Gen3 - phase settings not persisting after reboot**: the PRO WebUI uses elements `shelly_pro_3em_phase_mode`, `shelly_pro_3em_diverter_phase`, etc. (separate section from classic 3EM), but the backend only read/wrote `shelly_3em_*` keys. After reboot the phase dropdown reverted to "Three-phase Total". Fixed: GET `/config` now emits both key families; POST `/config` accepts `shelly_pro_3em_*` with fallback to `shelly_3em_*`. Both share the same `g_config.shelly_3em` struct.

---

## v1.3.3-pro - 1 June 2026 (build 37)

### Changes (builds 24-37)

- **i18n literal keys (boost)** corrected in ES/FR/DE/IT; race condition on initial WebUI load resolved.
- **Shelly polling** reduced from 1000 ms to 20 000 ms -- WebUI loads instantly without timeouts.
- **Channel 1 not starting after reboot** and OFF button sometimes ignored by scheduler -- both fixed.
- **WebUI polling** reduced from 500 ms to 2000 ms -- no timeouts, no console errors.
- **Universal proportional algorithm**: adaptive thresholds based on percentage of `rated_load_w`, guaranteed anti-overshoot, reduced cooldowns.
- **AUTO starts without requiring OFF-to-AUTO** cycle; interface 5-6x faster (GZIP 82%); inverter dropdown fixed after reboot.

---

## v1.3.3-pro - 1 June 2026 (build 23)

### New Features

- **Real Load Meter (PRO)**: new `LoadMeter` subsystem -- connect a Shelly Plug/1PM (Gen1, Gen2, Gen3) in series with the load to measure actual consumed power, replacing the PWM estimate `(duty/255) x rated_load_w`.
  - Automatic Shelly generation detection: tries `/rpc/Shelly.GetStatus` (Gen2/Gen3) with fallback to `/status` (Gen1).
  - Optional HTTP Basic authentication (username + password).
  - Polling every 2 s; automatic fallback to PWM estimate if meter is unreachable for more than 5 s.
  - Flag `load_power_from_meter` exposed in GET `/api/status`.
  - Full UI in the Meters tab. Password never sent in clear text to the browser (masked as `********`).
  - Full SPIFFS persistence (`/config.json`).

---

## v1.1.3-lite - 1 June 2026

### New Features

- **External Load Meter (LITE)**: connect a Shelly Plug or 1PM (Gen1/Gen2/Gen3) in series before the SolarDiverter to measure real consumed power. Replaces the PWM estimate -- REAL badge in energy flow dashboard.
- **i18n HTML rendering fix**: hints with `<code>`, `<strong>`, `<br>` tags now render correctly in WebUI (was showing raw HTML text).
- **Energy flow REAL badge**: load node shows green REAL badge when load meter is active.

---

## v1.3.3-pro - 15 May 2026 (build 18)

### Improvements

- **WiFi Setup - assigned IP displayed immediately**: during initial setup the device tests the WiFi connection before restarting (keeping the AP active for up to 20 s). If the connection succeeds, the obtained IP is shown prominently on the confirmation page and a browser tab with that IP is opened automatically. Implemented in both LITE and PRO.

---

## v1.3.3-pro - 12 May 2026 (build 17)

### New Features

- **AC-Coupled Battery - Marstek Venus E via Modbus TCP**: new section in the Meters tab to configure an independent AC battery (without a hybrid inverter). Supports:
  - **Marstek Venus E v3** -- native Ethernet port, direct router connection (Modbus TCP, port 502, slave 1, SOC reg 32104/10, power reg 32102 int16).
  - **Marstek Venus E v1/v2** -- via RS485-to-TCP converter (e.g. Elfin-EW11), registers 34002/30001.
  - All Modbus registers configurable via UI for compatibility with other battery models.
  - When active, AC battery SOC and power override the main inverter values in `battery_soc` and `battery_power_w`.
  - Polling every 5 s (backoff to 15 s after 3 consecutive failures); 60 s data timeout; `ac_battery_error` in `/api/status`.
  - Power sign: positive = charging, negative = discharging (SolarDiverter convention).
  - Live status (SOC%, Power W, Online/Error) visible in the configuration section.

---

## v1.3.3-pro - 12 May 2026 (builds 12-15)

### Bug Fixes

- **MQTT - boost slider caused entities momentarily unavailable** (build 15): moving the `boost_duration` slider in HA caused PubSubClient to disconnect and the broker to publish LWT "offline". Root cause: 1024-byte buffer shared between RX and TX caused collision, overflow and disconnection. Fixed: buffer increased from 1024 to 2048 bytes (`setBufferSize(2048)`) + 100 ms delay before publishing response.
- **BOOST via HA not working** (build 14): the MQTT `mode` handler cancelled boost on any received command, including when the HA SELECT re-confirmed the current mode. Fixed: boost is only cancelled when `new_mode != g_config.pwm.mode`.
- **BOOST - expiry did not respect per-channel mode** (build 14): on expiry firmware always restored `LoadMode::AUTO`. Fixed: each channel returns to its `ch_boost_prev_mode[i]` saved before boost.
- **OLED - BOOST active screen** (build 13): when BOOST is active the display automatically switches to a dedicated screen with duty% in large font, progress bar and remaining time. Returns to ENERGY screen automatically when boost ends.
- **MQTT - publish throttle 5 s to 2 s** (build 13): minimum interval between periodic state publications reduced to 2000 ms.
- **MQTT - immediate publish after command** (build 12): after any received command state is published in the same loop cycle (< 100 ms). HA confirms instantly without retransmission.
- **MQTT - immediate publish after reconnect** (build 12): `pending_state_publish_ = true` set immediately after successful connection.
- **Boot protection - only blocks `mode=OFF`** (build 12): previously all `mode` commands were blocked for 30 s after boot. Now only `OFF` is blocked; `AUTO` and `MANUAL` pass through immediately.
- **MQTT binary sensors always reporting OFF**: `payload_on` was compared against the raw JSON string instead of the deserialised boolean. All binary sensors now correctly report `ON`/`OFF` in Home Assistant.
- **BOOST percentage inconsistent between panels**: channel panel used JS `Math.round()`, C++ API used integer truncation. Fixed with `roundf()` in C++.
- **Boost mode blocked when global mode was OFF**: `load_control.cpp` checked `mode != AUTO` before running Boost. The OFF-without-Boost path is now handled separately.
- **TRIAC thermal protection bypassed during Boost**: TRIAC max temperature check was skipped in the Boost path. Temperature guard is now applied before any duty in Boost mode.
- **PWM showing 100% in state after OFF**: the OFF path only zeroed legacy channel 0 but did not clear `g_system_state.ch_duty[]`. Fixed: OFF path iterates all 4 channels.
- **SOC history lost after reboot**: the SOC ring buffer was never saved to NVS. Added NVS save/load; `saveToNVS()` is now called after each SOC sample.
- **SOC=0 saved incorrectly**: guard `soc_pct < 0.0f` allowed SOC=0 to be written when no battery is configured. Fixed to `soc_pct <= 0.0f`.
- **Diverter power display inconsistent with configuration**: on save, channels with the old `rated_load_w` value are automatically updated to the new global value.
- **Operating mode reverted in HA after MQTT command**: `processMQTT()` published state with stale `config_` local copy. Fixed: config fields synchronised from `g_config` before each `publishState`.
- **Boost always returning to 80% when activated via HA**: fallback in `POST /api/boost` changed from hardcoded 80 to `g_system_state.boost_duty_pct`.
- **Phantom power values with no data source**: when "None" was selected, power fields retained values from a previous session. Fixed: when `type == "none"`, all power values are explicitly zeroed.
- **"None" source status showing colour and IP**: fixed to display neutral "No data source configured" with no colour and no IP.

### New Features

- **"None" option in source configuration**: users without solar/grid readings can select "None" (No data source) in the inverter selector. The diverter operates in MANUAL or BOOST mode. AUTO mode is unavailable.

---

## v1.3.2-pro - 7 May 2026

### New Features

- **8 DS18B20 sensor slots**: increased from 5 to 8 sensors on the 1-Wire bus (water, TRIAC, environment, extra1..extra5).
- **Editable environment sensor name**: new `env_name` field allows renaming the ambient sensor in the UI (up to 24 characters).
- **Per-channel PWM thermal control**:
  - Each of the 4 channels can be associated with a specific probe or left without one.
  - **Minimum temperature**: forces channel to a configurable minimum duty (0-100%) while probe is below threshold -- ideal for underfloor heating or secondary tank.
  - **Maximum temperature**: ejects channel from cascade when probe reaches threshold. Cascade redistributes duty to remaining channels.
  - **Individual hysteresis** (degrees C) per channel.
  - Works in cascade mode and single-channel mode.

### Compatibility

- Backwards-compatible: all new fields have safe defaults. v1.2.x configs load without change.
- Global Min Temp (`min_temp_water`) remains active for channels without an assigned `temp_sensor_role`.
- Global TRIAC Max Temp retains absolute priority.
- Priority order: TRIAC Max Temp (global) > Min Temp Safety (global) > Per-Channel Max Temp > Cascade > Per-Channel Min Temp.

### Technical

- `MAX_SENSORS` increased from 5 to 8 in `temperature_sensor.h`.
- `PWMChannelConfig` adds 7 fields per channel: `temp_sensor_role`, `temp_min_enabled`, `temp_min_C`, `temp_min_duty`, `temp_max_enabled`, `temp_max_C`, `temp_hysteresis_C`.
- New static helper `resolveChannelTempC()` maps role string to current temperature reading.
- `applyDutyAll()` rewritten to integrate eviction (max-temp) and force (min-temp) with persistent per-channel hysteresis state.
- 132 translation keys added (22 keys x 6 languages: PT/EN/ES/FR/DE/IT).

### Hardware Note

- DS18B20 can operate at 5 V (better noise margin on long cables), but the 4.7 kOhm pull-up resistor on the data pin must go to 3.3 V to protect the ESP32 GPIO2 input (VIH max ~3.6 V).

---

## v1.2.0-pro - 29 April 2026

### New Features

- **Multi-Channel Cascade**: automatic distribution of solar surplus across multiple loads in sequence. When channel 1 reaches the spillover threshold (`spillover_on_pct`, default 90%), surplus flows to channel 2, then 3 and 4. Supports up to 4 independent loads (e.g. hot water tank, HVAC, EV charger, pool pump).
- **Anti-oscillation hysteresis**: each channel has two thresholds (`spillover_on_pct` and `spillover_off_pct`), preventing rapid on/off cycling.
- **Configurable cascade order** via Web UI: define channel priority sequence without hardware changes.
- **Per-channel settings**: name, rated power (W), max duty, cascade order, ON threshold %, OFF threshold %.
- **6 languages**: complete translations for PT/EN/ES/FR/DE/IT of the new cascade UI.

### Compatibility

- Backwards-compatible: `cascade_enabled = false` by default -- behaviour identical to v1.1.x.
- Schedules continue to override cascade on the target channel.
- Min Temp Safety retains absolute priority over cascade and AUTO.
- Peak Shaving and Battery Priority are applied before cascade distribution.

### Technical

- New SPIFFS fields: `pwm_cascade_enabled` and per-channel `order`, `spillover_on_pct`, `spillover_off_pct`.
- New helper `LoadControl::applyDutyAll()` replaces all direct `pwm_driver_->setDuty()` calls in the AUTO path.

---

## v1.1.3-pro - 26 April 2026

### Bug Fixes

- **NVS persistence (CRITICAL)**: `source.profile_id` is now saved and restored in NVS via new `setStr/getStr "src_profile"` pair. Previously, after restart the UI dropdown showed "-- Select brand --" even when the data source was operational.
- **TCP socket leak (HTTP drivers)**: fixed in all HTTP drivers (`shelly_http`, `shelly_gen3`, `shelly_3em`, `shelly_pro`, `fronius`, `freeds`, `freepocket`, `easyhan`, `enphase_envoy`). All now have `client.setTimeout(2000)`, `http.setTimeout(2000)` and `client.stop()` on all exit paths -- eliminates socket exhaustion after extended uptime.

### Safety

- **Battery Priority mode ON by default**: prevents accidental battery discharge in hybrid systems on first boot.

### UI / UX

- Source configuration: Port and Modbus ID fields hidden by default, visible only for Modbus/SunSpec protocols.
- Modbus Scanner: wrapped in collapsible `<details>` element.
- Sensors tab: 5 sub-sections with coloured backgrounds for clear visual separation.
- Network tab: 3 coloured blocks (WiFi, DHCP/IP, DNS).

---

## v1.1.1-pro / v1.1.1-lite - April 2026

### Architecture

- **Energy Source abstraction layer**: pluggable `EnergySource` interface with standardised API. `SourceFactory` creates sources dynamically from configuration. `EnergySourceCapabilities` -- each source declares what it provides (export, PV, SOC, ESS, per-phase data). Data freshness tracking (`getLastUpdateMs()`) for slow sources.
- **DiverterLogic module**: `DiverterLogic::calculateDiverterPower()` -- 4-level hierarchical algorithm: battery max charge limit, ESS available power, SOC-only (SOC > 95%), grid export only (universal fallback). Battery discharge protection at all levels.
- **Dual NVS/SPIFFS config system**: `NVSConfig` class for atomic NVS storage of critical settings. `ConfigManager` dual strategy: NVS first, SPIFFS as fallback. Rate-limited saves to prevent flash wear. Auto-rebuild of SPIFFS from NVS if JSON is corrupted.
- **Centralised logging**: circular `LogBuffer` -- 50x128 chars fixed, zero heap fragmentation. NTP timestamps in logs (fallback to `millis()`). Level filtering (`LOG_ERROR`, `LOG_WARN`, `LOG_INFO`, `LOG_DEBUG`). Production level via build flag: `-D LOG_LEVEL_RELEASE=1` (WARN+ERROR only).
- **Activation system**: Ed25519 activation via `lite_activation.h` / `pro_activation.h` -- signature verification against Chip ID. Activation keys persist in NVS between reflashes.

### New Energy Source Integrations (3 to 27+)

v1.0.3 supported only Shelly EM, Shelly 3EM and Modbus RTU inverter. v1.1.1 adds:

**Shelly meters**: Shelly EM Gen1 (HTTP), Shelly Pro 3EM Gen2 (HTTP), Shelly Gen3 (HTTP), Shelly 3EM with phases (HTTP).

**Modbus TCP inverters**: FoxESS, Growatt, Solax TCP, GoodWe, Sigenergy, Solis/Ginlong TCP, Huawei SUN2000, SolarEdge (SunSpec), SMA Sunny Boy/Tripower, Generic Modbus TCP.

**Modbus RTU meters**: SDM120/DDS238, Solax RTU, Solis RTU.

**HTTP integrations**: Fronius Solar API, FreeDS, FreePocket (Solax), Solax Cloud, Enphase Envoy (v5+v7 JWT), EasyHAN, Onofre HAN (SSE).

**Other**: MQTT Energy Source (topic subscription for grid/solar/battery/SOC), Simulated (testing).

**Inverter profile database**: `inverter_profiles.json` -- JSON database with brands, models, connection types, default ports and hints. Cascading dropdown (Brand to Model) in WebUI, auto-fills IP/port/Modbus ID.

### Security

- HTTP authentication (optional username/password for WebUI).
- Brute-force lockout: 3 failures = 25 s lockout, 2 s delay per failed attempt, 5 min rolling window.
- Rate limiting: maximum 25 req/s, DoS protection.
- Input sanitisation: `sanitizeString()` on all HTTP inputs.
- Auth required for OTA: uploads rejected without valid credentials.
- WiFi AP changed from open to WPA2 (`12345678`).
