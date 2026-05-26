"""Number platform — manual duty, boost duty, boost duration per channel."""
from __future__ import annotations

import asyncio
import logging

import aiohttp
from homeassistant.components.number import NumberEntity, NumberMode
from homeassistant.const import PERCENTAGE, UnitOfTime
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback
from homeassistant.helpers.update_coordinator import CoordinatorEntity

from . import SolarDiverterConfigEntry
from .coordinator import SolarDiverterCoordinator
from .sensor import _get_channel, make_device_info

_LOGGER = logging.getLogger(__name__)


async def async_setup_entry(
    hass: HomeAssistant,
    entry: SolarDiverterConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    coordinator: SolarDiverterCoordinator = entry.runtime_data
    data = coordinator.data or {}
    entities = []

    # Per-channel numbers (from /status channels[] for runtime values,
    # from /config pwm_channels[] for config values)
    config_channels = data.get("pwm_channels", [])  # from /config merged into data

    for ch in data.get("channels", []):
        if not ch.get("enabled", False):
            continue
        idx = ch.get("id", 0)
        ch_name = ch.get("name") or f"Channel {idx + 1}"

        # Find matching config channel for duty/boost config
        cfg_ch = next((c for c in config_channels if c.get("channel") == idx), {})

        # Manual duty % (0-100)
        entities.append(ChannelManualDutyNumber(coordinator, entry, idx, ch_name, cfg_ch))

        # Max duty % (0-100)
        entities.append(ChannelMaxDutyNumber(coordinator, entry, idx, ch_name, cfg_ch))

        # Boost duration (minutes, 1-480)
        entities.append(ChannelBoostDurationNumber(coordinator, entry, idx, ch_name, cfg_ch))

        # Boost duty % (0-100)
        entities.append(ChannelBoostDutyNumber(coordinator, entry, idx, ch_name, cfg_ch))

        # Temperature limits (if sensor role set)
        role = cfg_ch.get("temp_sensor_role", "")
        if role:
            entities.append(ChannelTempMaxNumber(coordinator, entry, idx, ch_name, cfg_ch))
            entities.append(ChannelTempMinNumber(coordinator, entry, idx, ch_name, cfg_ch))

    async_add_entities(entities)


class _ChannelNumber(CoordinatorEntity[SolarDiverterCoordinator], NumberEntity):
    """Base class for channel-related Number entities."""

    _attr_has_entity_name = True
    _attr_mode = NumberMode.BOX

    def __init__(self, coordinator, entry, ch_idx: int) -> None:
        super().__init__(coordinator)
        self._ch_idx = ch_idx
        self._entry = entry
        self._attr_device_info = make_device_info(coordinator, entry)

    async def _post_config(self, payload: dict) -> None:
        coordinator = self.coordinator
        from homeassistant.helpers.aiohttp_client import async_get_clientsession
        session = async_get_clientsession(coordinator.hass)
        url = f"http://{coordinator.host}:{coordinator.port}/config"
        auth = aiohttp.BasicAuth(coordinator._username, coordinator._password) if coordinator._username else None
        try:
            async with asyncio.timeout(8):
                async with session.post(url, json=payload, auth=auth) as resp:
                    if resp.status not in (200, 204):
                        _LOGGER.warning("[SolarDiverter] POST /config %s", resp.status)
        except Exception as err:  # noqa: BLE001
            _LOGGER.error("[SolarDiverter] POST /config: %s", err)


class ChannelManualDutyNumber(_ChannelNumber):
    """Manual PWM duty for a channel (%)."""

    _attr_native_min_value = 0
    _attr_native_max_value = 100
    _attr_native_step = 1
    _attr_native_unit_of_measurement = PERCENTAGE
    _attr_icon = "mdi:knob"

    def __init__(self, coordinator, entry, ch_idx, ch_name, cfg_ch) -> None:
        super().__init__(coordinator, entry, ch_idx)
        self._cfg_ch = cfg_ch
        self._attr_unique_id = f"{entry.unique_id}_ch{ch_idx}_manual_duty"
        self._attr_name = f"{ch_name} Manual Duty"

    @property
    def native_value(self) -> float | None:
        ch = _get_channel(self.coordinator.data or {}, self._ch_idx)
        if ch is None:
            return self._cfg_ch.get("ch_manual_duty", 0)
        # duty_pct from status reflects current duty; manual_duty is the set-point
        return self._cfg_ch.get("ch_manual_duty", ch.get("duty_pct", 0))

    async def async_set_native_value(self, value: float) -> None:
        duty_byte = round(value * 255 / 100)
        payload = {"pwm_channels": [{"channel": self._ch_idx, "ch_manual_duty": duty_byte}]}
        await self._post_config(payload)
        await self.coordinator.async_request_refresh()


class ChannelMaxDutyNumber(_ChannelNumber):
    """Maximum PWM duty for a channel (AUTO mode ceiling, %)."""

    _attr_native_min_value = 0
    _attr_native_max_value = 100
    _attr_native_step = 1
    _attr_native_unit_of_measurement = PERCENTAGE
    _attr_icon = "mdi:speedometer"

    def __init__(self, coordinator, entry, ch_idx, ch_name, cfg_ch) -> None:
        super().__init__(coordinator, entry, ch_idx)
        self._cfg_ch = cfg_ch
        self._attr_unique_id = f"{entry.unique_id}_ch{ch_idx}_max_duty"
        self._attr_name = f"{ch_name} Max Duty"

    @property
    def native_value(self) -> float | None:
        raw = self._cfg_ch.get("max_duty", 255)
        return round(raw * 100 / 255)

    async def async_set_native_value(self, value: float) -> None:
        duty_byte = round(value * 255 / 100)
        payload = {"pwm_channels": [{"channel": self._ch_idx, "max_duty": duty_byte}]}
        await self._post_config(payload)
        await self.coordinator.async_request_refresh()


class ChannelBoostDurationNumber(_ChannelNumber):
    """Boost duration for a channel (minutes)."""

    _attr_native_min_value = 1
    _attr_native_max_value = 480
    _attr_native_step = 1
    _attr_native_unit_of_measurement = UnitOfTime.MINUTES
    _attr_icon = "mdi:timer-outline"

    def __init__(self, coordinator, entry, ch_idx, ch_name, cfg_ch) -> None:
        super().__init__(coordinator, entry, ch_idx)
        self._cfg_ch = cfg_ch
        self._attr_unique_id = f"{entry.unique_id}_ch{ch_idx}_boost_duration"
        self._attr_name = f"{ch_name} Boost Duration"

    @property
    def native_value(self) -> float:
        return self._cfg_ch.get("boost_duration_min", 60) or 60

    async def async_set_native_value(self, value: float) -> None:
        payload = {"pwm_channels": [{"channel": self._ch_idx, "boost_duration_min": int(value)}]}
        await self._post_config(payload)
        await self.coordinator.async_request_refresh()


class ChannelBoostDutyNumber(_ChannelNumber):
    """Boost duty for a channel (%)."""

    _attr_native_min_value = 0
    _attr_native_max_value = 100
    _attr_native_step = 1
    _attr_native_unit_of_measurement = PERCENTAGE
    _attr_icon = "mdi:lightning-bolt-circle"

    def __init__(self, coordinator, entry, ch_idx, ch_name, cfg_ch) -> None:
        super().__init__(coordinator, entry, ch_idx)
        self._cfg_ch = cfg_ch
        self._attr_unique_id = f"{entry.unique_id}_ch{ch_idx}_boost_duty"
        self._attr_name = f"{ch_name} Boost Duty"

    @property
    def native_value(self) -> float:
        raw = self._cfg_ch.get("boost_duty", 255)
        return round(raw * 100 / 255)

    async def async_set_native_value(self, value: float) -> None:
        duty_byte = round(value * 255 / 100)
        payload = {"pwm_channels": [{"channel": self._ch_idx, "boost_duty": duty_byte}]}
        await self._post_config(payload)
        await self.coordinator.async_request_refresh()


class ChannelTempMaxNumber(_ChannelNumber):
    """Temperature cutoff limit for a channel (°C)."""

    _attr_native_min_value = 30
    _attr_native_max_value = 90
    _attr_native_step = 0.5
    _attr_native_unit_of_measurement = "°C"
    _attr_icon = "mdi:thermometer-high"

    def __init__(self, coordinator, entry, ch_idx, ch_name, cfg_ch) -> None:
        super().__init__(coordinator, entry, ch_idx)
        self._cfg_ch = cfg_ch
        self._attr_unique_id = f"{entry.unique_id}_ch{ch_idx}_temp_max"
        self._attr_name = f"{ch_name} Temp Max"

    @property
    def native_value(self) -> float:
        return self._cfg_ch.get("temp_max_C", 60.0)

    async def async_set_native_value(self, value: float) -> None:
        payload = {"pwm_channels": [{"channel": self._ch_idx, "temp_max_C": value, "temp_max_enabled": True}]}
        await self._post_config(payload)
        await self.coordinator.async_request_refresh()


class ChannelTempMinNumber(_ChannelNumber):
    """Temperature safety minimum for a channel (°C)."""

    _attr_native_min_value = 20
    _attr_native_max_value = 75
    _attr_native_step = 0.5
    _attr_native_unit_of_measurement = "°C"
    _attr_icon = "mdi:thermometer-low"

    def __init__(self, coordinator, entry, ch_idx, ch_name, cfg_ch) -> None:
        super().__init__(coordinator, entry, ch_idx)
        self._cfg_ch = cfg_ch
        self._attr_unique_id = f"{entry.unique_id}_ch{ch_idx}_temp_min"
        self._attr_name = f"{ch_name} Temp Min"

    @property
    def native_value(self) -> float:
        return self._cfg_ch.get("temp_min_C", 40.0)

    async def async_set_native_value(self, value: float) -> None:
        payload = {"pwm_channels": [{"channel": self._ch_idx, "temp_min_C": value, "temp_min_enabled": True}]}
        await self._post_config(payload)
        await self.coordinator.async_request_refresh()
