# Implemented Integrations (local copy)

These integrations were added/registered in the project and are available via the `Meters` UI.

- Shelly EM (HTTP) — existing, tested
- FoxEss (Modbus TCP) — existing
- Growatt (Modbus TCP) — existing
- Solax (Modbus RTU) — existing
- Fronius (HTTP) — existing
- GoodWe (Modbus TCP) — existing
- FreeDS (HTTP) — existing
- Onofre (SSE) — existing
- Modbus Generic — existing (used as fallback)
- Simulated — existing

New wrapper integrations (added as basic wrappers around the generic Modbus client):

- Huawei (Modbus TCP) — `include/models/sources/huawei_tcp.h` — MARKED: TESTING
- SolarEdge (Modbus TCP / SunSpec) — `include/models/sources/solaredge_tcp.h` — MARKED: TESTING
- SMA (Modbus TCP) — `include/models/sources/sma_tcp.h` — MARKED: TESTING

Notes:
- The three new wrappers are simple thin classes that reuse `ModbusTcpGenericSource` with common register defaults. They are intentionally conservative and marked as `TESTING` until validated with real hardware because register maps and scale factors vary by firmware/model.
- `SourceFactory` was updated to instantiate these wrappers when `type` is `huawei_tcp`, `solaredge_tcp` or `sma_tcp`.
- If you want, I can now:
  - expand and harden each wrapper with model-specific register maps fetched from GitHub vendors, or
  - add automated detection routines (probe registers) to auto-select correct mapping.
