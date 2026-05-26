"""Sensor platform for SolarDiverter — power, temperature, per-channel status."""
from __future__ import annotations

from dataclasses import dataclass
from typing import Any

from homeassistant.components.sensor import (
    SensorDeviceClass,
    SensorEntity,
    SensorEntityDescription,
    SensorStateClass,
)
from homeassistant.const import (
    PERCENTAGE,
    UnitOfEnergy,
    UnitOfPower,
    UnitOfTemperature,
)
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity import DeviceInfo
from homeassistant.helpers.entity_platform import AddEntitiesCallback
from homeassistant.helpers.update_coordinator import CoordinatorEntity

from . import SolarDiverterConfigEntry
from .const import DOMAIN
from .coordinator import SolarDiverterCoordinator

LOAD_MODE_NAMES = {0: "off", 1: "auto", 2: "manual", 3: "boost"}


@dataclass(frozen=True, kw_only=True)
class SDSensorDescription(SensorEntityDescription):
    precision: int = 1


# ── Global / power sensors ────────────────────────────────────────────────────
GLOBAL_SENSORS: tuple[SDSensorDescription, ...] = (
    SDSensorDescription(
        key="solar_power",
        name="Solar Power",
        native_unit_of_measurement=UnitOfPower.WATT,
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        suggested_display_precision=0,
        precision=0,
    ),
    SDSensorDescription(
        key="grid_power",
        name="Grid Power",
        native_unit_of_measurement=UnitOfPower.WATT,
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        suggested_display_precision=0,
        precision=0,
    ),
    SDSensorDescription(
        key="excess_power",
        name="Excess Power",
        native_unit_of_measurement=UnitOfPower.WATT,
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        suggested_display_precision=0,
        precision=0,
    ),
    SDSensorDescription(
        key="house_power",
        name="House Power",
        native_unit_of_measurement=UnitOfPower.WATT,
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        suggested_display_precision=0,
        precision=0,
    ),
    SDSensorDescription(
        key="battery_power",
        name="Battery Power",
        native_unit_of_measurement=UnitOfPower.WATT,
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        suggested_display_precision=0,
        precision=0,
    ),
    SDSensorDescription(
        key="battery_soc",
        name="Battery SOC",
        native_unit_of_measurement=PERCENTAGE,
        device_class=SensorDeviceClass.BATTERY,
        state_class=SensorStateClass.MEASUREMENT,
        suggested_display_precision=0,
        precision=0,
    ),
    SDSensorDescription(
        key="energy_today_kwh",
        name="Energy Diverted Today",
        native_unit_of_measurement=UnitOfEnergy.KILO_WATT_HOUR,
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        suggested_display_precision=2,
        precision=2,
        icon="mdi:lightning-bolt",
    ),
    SDSensorDescription(
        key="temp_water",
        name="Water Temperature",
        native_unit_of_measurement=UnitOfTemperature.CELSIUS,
        device_class=SensorDeviceClass.TEMPERATURE,
        state_class=SensorStateClass.MEASUREMENT,
        suggested_display_precision=1,
        precision=1,
    ),
    SDSensorDescription(
        key="temp_triac",
        name="Triac Temperature",
        native_unit_of_measurement=UnitOfTemperature.CELSIUS,
        device_class=SensorDeviceClass.TEMPERATURE,
        state_class=SensorStateClass.MEASUREMENT,
        suggested_display_precision=1,
        precision=1,
    ),
    SDSensorDescription(
        key="temp_env",
        name="Ambient Temperature",
        native_unit_of_measurement=UnitOfTemperature.CELSIUS,
        device_class=SensorDeviceClass.TEMPERATURE,
        state_class=SensorStateClass.MEASUREMENT,
        suggested_display_precision=1,
        precision=1,
    ),
)

EXTRA_TEMP_KEYS = ["temp_extra", "temp_extra2", "temp_extra3", "temp_extra4", "temp_extra5"]
EXTRA_NAME_KEYS = [
    "extra_sensor_name", "extra2_sensor_name", "extra3_sensor_name",
    "extra4_sensor_name", "extra5_sensor_name",
]


async def async_setup_entry(
    hass: HomeAssistant,
    entry: SolarDiverterConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    coordinator: SolarDiverterCoordinator = entry.runtime_data
    data = coordinator.data or {}
    entities: list = []

    # Global sensors
    for desc in GLOBAL_SENSORS:
        if desc.key in data:
            entities.append(SolarDiverterSensor(coordinator, entry, desc))

    # Extra DS18B20 temperature sensors (dynamic names)
    for temp_key, name_key in zip(EXTRA_TEMP_KEYS, EXTRA_NAME_KEYS):
        raw = data.get(temp_key)
        if raw is not None:
            try:
                fv = float(raw)
                if fv <= -126 or fv >= 84.9:
                    continue
            except (TypeError, ValueError):
                continue
            label = data.get(name_key) or temp_key.replace("_", " ").title()
            entities.append(SolarDiverterSensor(
                coordinator, entry,
                SDSensorDescription(
                    key=temp_key,
                    name=label,
                    native_unit_of_measurement=UnitOfTemperature.CELSIUS,
                    device_class=SensorDeviceClass.TEMPERATURE,
                    state_class=SensorStateClass.MEASUREMENT,
                    suggested_display_precision=1,
                    precision=1,
                ),
            ))

    # Per-channel sensors (from channels[] array in /status)
    for ch in data.get("channels", []):
        idx = ch.get("id", 0)
        if not ch.get("enabled", False):
            continue
        ch_name = ch.get("name") or f"Channel {idx + 1}"

        entities.append(ChannelFieldSensor(
            coordinator, entry, idx, "duty_pct",
            SDSensorDescription(
                key=f"ch{idx}_duty_pct",
                name=f"{ch_name} Duty",
                native_unit_of_measurement=PERCENTAGE,
                state_class=SensorStateClass.MEASUREMENT,
                suggested_display_precision=0,
                precision=0,
                icon="mdi:sine-wave",
            ),
        ))
        entities.append(ChannelFieldSensor(
            coordinator, entry, idx, "power_w",
            SDSensorDescription(
                key=f"ch{idx}_power_w",
                name=f"{ch_name} Power",
                native_unit_of_measurement=UnitOfPower.WATT,
                device_class=SensorDeviceClass.POWER,
                state_class=SensorStateClass.MEASUREMENT,
                suggested_display_precision=0,
                precision=0,
            ),
        ))
        entities.append(ChannelModeSensor(coordinator, entry, idx, ch_name))

        # Temperature associated with this channel
        if ch.get("temp_value") is not None:
            entities.append(ChannelFieldSensor(
                coordinator, entry, idx, "temp_value",
                SDSensorDescription(
                    key=f"ch{idx}_temp",
                    name=f"{ch_name} Temperature",
                    native_unit_of_measurement=UnitOfTemperature.CELSIUS,
                    device_class=SensorDeviceClass.TEMPERATURE,
                    state_class=SensorStateClass.MEASUREMENT,
                    suggested_display_precision=1,
                    precision=1,
                ),
                temp_guard=True,
            ))

    async_add_entities(entities)


def make_device_info(coordinator: SolarDiverterCoordinator, entry: Any) -> DeviceInfo:
    return DeviceInfo(
        identifiers={(DOMAIN, entry.unique_id)},
        name=f"SolarDiverter ({coordinator.host})",
        manufacturer="SolarDiverter",
        model="PRO ESP32",
        sw_version=(coordinator.data or {}).get("firmware_version", "unknown"),
        configuration_url=f"http://{coordinator.host}:{coordinator.port}",
    )


def _get_channel(data: dict, ch_idx: int) -> dict | None:
    for ch in data.get("channels", []):
        if ch.get("id") == ch_idx:
            return ch
    return None


class SolarDiverterSensor(CoordinatorEntity[SolarDiverterCoordinator], SensorEntity):
    """Global sensor (power, temperature, energy)."""

    entity_description: SDSensorDescription
    _attr_has_entity_name = True

    def __init__(self, coordinator, entry, description: SDSensorDescription) -> None:
        super().__init__(coordinator)
        self.entity_description = description
        self._attr_unique_id = f"{entry.unique_id}_{description.key}"
        self._attr_device_info = make_device_info(coordinator, entry)

    @property
    def native_value(self):
        if not self.coordinator.data:
            return None
        val = self.coordinator.data.get(self.entity_description.key)
        if val is None:
            return None
        try:
            fval = float(val)
            if self.entity_description.device_class == SensorDeviceClass.TEMPERATURE:
                if fval <= -126.0 or fval >= 84.9:
                    return None
            return round(fval, self.entity_description.precision)
        except (TypeError, ValueError):
            return str(val)


class ChannelFieldSensor(CoordinatorEntity[SolarDiverterCoordinator], SensorEntity):
    """Sensor for a numeric field of a PWM channel."""

    entity_description: SDSensorDescription
    _attr_has_entity_name = True

    def __init__(self, coordinator, entry, ch_idx: int, field: str, description: SDSensorDescription, temp_guard: bool = False) -> None:
        super().__init__(coordinator)
        self.entity_description = description
        self._ch_idx = ch_idx
        self._field = field
        self._temp_guard = temp_guard
        self._attr_unique_id = f"{entry.unique_id}_{description.key}"
        self._attr_device_info = make_device_info(coordinator, entry)

    @property
    def native_value(self):
        if not self.coordinator.data:
            return None
        ch = _get_channel(self.coordinator.data, self._ch_idx)
        if ch is None:
            return None
        val = ch.get(self._field)
        if val is None:
            return None
        try:
            fval = float(val)
            if self._temp_guard and (fval <= -126.0 or fval >= 84.9):
                return None
            return round(fval, self.entity_description.precision)
        except (TypeError, ValueError):
            return None


class ChannelModeSensor(CoordinatorEntity[SolarDiverterCoordinator], SensorEntity):
    """Sensor that shows the current mode of a PWM channel as text."""

    _attr_has_entity_name = True

    def __init__(self, coordinator, entry, ch_idx: int, ch_name: str) -> None:
        super().__init__(coordinator)
        self._ch_idx = ch_idx
        self._attr_unique_id = f"{entry.unique_id}_ch{ch_idx}_mode"
        self._attr_name = f"{ch_name} Mode"
        self._attr_icon = "mdi:cog"
        self._attr_device_info = make_device_info(coordinator, entry)

    @property
    def native_value(self) -> str | None:
        if not self.coordinator.data:
            return None
        ch = _get_channel(self.coordinator.data, self._ch_idx)
        if ch is None:
            return None
        return LOAD_MODE_NAMES.get(ch.get("mode"), "unknown")
