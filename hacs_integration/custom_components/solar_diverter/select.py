"""Select platform — PWM mode per channel (OFF / AUTO / MANUAL / BOOST)."""
from __future__ import annotations

import asyncio
import logging

import aiohttp
from homeassistant.components.select import SelectEntity
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback
from homeassistant.helpers.update_coordinator import CoordinatorEntity

from . import SolarDiverterConfigEntry
from .coordinator import SolarDiverterCoordinator
from .sensor import _get_channel, make_device_info

_LOGGER = logging.getLogger(__name__)

# Map display name → LoadMode integer sent to device
MODE_TO_INT = {"off": 0, "auto": 1, "manual": 2, "boost": 3}
INT_TO_MODE = {v: k for k, v in MODE_TO_INT.items()}
MODE_OPTIONS = list(MODE_TO_INT.keys())


async def async_setup_entry(
    hass: HomeAssistant,
    entry: SolarDiverterConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    coordinator: SolarDiverterCoordinator = entry.runtime_data
    data = coordinator.data or {}
    entities = []

    for ch in data.get("channels", []):
        if not ch.get("enabled", False):
            continue
        idx = ch.get("id", 0)
        ch_name = ch.get("name") or f"Channel {idx + 1}"
        entities.append(ChannelModeSelect(coordinator, entry, idx, ch_name))

    async_add_entities(entities)


class ChannelModeSelect(CoordinatorEntity[SolarDiverterCoordinator], SelectEntity):
    """Select entity to control the operating mode of a PWM channel."""

    _attr_has_entity_name = True
    _attr_options = MODE_OPTIONS
    _attr_icon = "mdi:cog-outline"

    def __init__(self, coordinator, entry, ch_idx: int, ch_name: str) -> None:
        super().__init__(coordinator)
        self._ch_idx = ch_idx
        self._entry = entry
        self._attr_unique_id = f"{entry.unique_id}_ch{ch_idx}_mode_select"
        self._attr_name = f"{ch_name} Mode"
        self._attr_device_info = make_device_info(coordinator, entry)

    @property
    def current_option(self) -> str | None:
        if not self.coordinator.data:
            return None
        ch = _get_channel(self.coordinator.data, self._ch_idx)
        if ch is None:
            return None
        return INT_TO_MODE.get(ch.get("mode"), "off")

    async def async_select_option(self, option: str) -> None:
        mode_int = MODE_TO_INT.get(option, 0)
        payload = {
            "pwm_channels": [
                {"channel": self._ch_idx, "ch_mode": mode_int}
            ]
        }
        await self._post_config(payload)
        await self.coordinator.async_request_refresh()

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
                        _LOGGER.warning("[SolarDiverter] POST /config returned %s", resp.status)
        except Exception as err:  # noqa: BLE001
            _LOGGER.error("[SolarDiverter] POST /config failed: %s", err)
