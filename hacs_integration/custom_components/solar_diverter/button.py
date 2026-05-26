"""Button platform — Boost ON / Boost OFF per channel."""
from __future__ import annotations

import asyncio
import logging

import aiohttp
from homeassistant.components.button import ButtonEntity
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

    for ch in data.get("channels", []):
        if not ch.get("enabled", False):
            continue
        idx = ch.get("id", 0)
        ch_name = ch.get("name") or f"Channel {idx + 1}"
        entities.append(BoostStartButton(coordinator, entry, idx, ch_name))
        entities.append(BoostStopButton(coordinator, entry, idx, ch_name))

    async_add_entities(entities)


class _BoostButton(CoordinatorEntity[SolarDiverterCoordinator], ButtonEntity):
    """Base for boost buttons."""

    _attr_has_entity_name = True

    def __init__(self, coordinator, entry, ch_idx: int, ch_name: str) -> None:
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

    async def _post_boost(self, payload: dict) -> None:
        """POST to /api/boost (global boost, affects channel 1)."""
        coordinator = self.coordinator
        from homeassistant.helpers.aiohttp_client import async_get_clientsession
        session = async_get_clientsession(coordinator.hass)
        url = f"http://{coordinator.host}:{coordinator.port}/api/boost"
        auth = aiohttp.BasicAuth(coordinator._username, coordinator._password) if coordinator._username else None
        try:
            async with asyncio.timeout(8):
                async with session.post(url, json=payload, auth=auth) as resp:
                    if resp.status not in (200, 204):
                        _LOGGER.warning("[SolarDiverter] POST /api/boost %s", resp.status)
        except Exception as err:  # noqa: BLE001
            _LOGGER.error("[SolarDiverter] POST /api/boost: %s", err)


class BoostStartButton(_BoostButton):
    """Activates BOOST mode on a channel using its configured duration and duty."""

    _attr_icon = "mdi:lightning-bolt"

    def __init__(self, coordinator, entry, ch_idx: int, ch_name: str) -> None:
        super().__init__(coordinator, entry, ch_idx, ch_name)
        self._attr_unique_id = f"{entry.unique_id}_ch{ch_idx}_boost_start"
        self._attr_name = f"{ch_name} Boost Start"

    async def async_press(self) -> None:
        data = self.coordinator.data or {}
        cfg_ch = next(
            (c for c in data.get("pwm_channels", []) if c.get("channel") == self._ch_idx),
            {},
        )
        duration_min = cfg_ch.get("boost_duration_min", 60) or 60
        boost_duty_raw = cfg_ch.get("boost_duty", 255)
        duty_pct = round(boost_duty_raw * 100 / 255) if boost_duty_raw else 80

        if self._ch_idx == 0:
            # Channel 1: use /api/boost (legacy + per-channel sync)
            await self._post_boost({"duration_min": duration_min, "duty_pct": duty_pct})
        else:
            # Other channels: set mode to BOOST via /config
            await self._post_config({"pwm_channels": [{"channel": self._ch_idx, "ch_mode": 3}]})

        await self.coordinator.async_request_refresh()


class BoostStopButton(_BoostButton):
    """Cancels BOOST mode on a channel and restores AUTO."""

    _attr_icon = "mdi:lightning-bolt-off"

    def __init__(self, coordinator, entry, ch_idx: int, ch_name: str) -> None:
        super().__init__(coordinator, entry, ch_idx, ch_name)
        self._attr_unique_id = f"{entry.unique_id}_ch{ch_idx}_boost_stop"
        self._attr_name = f"{ch_name} Boost Stop"

    async def async_press(self) -> None:
        if self._ch_idx == 0:
            # Channel 1: cancel via /api/boost
            await self._post_boost({"duration_min": 0})
        else:
            # Restore AUTO on other channels
            await self._post_config({"pwm_channels": [{"channel": self._ch_idx, "ch_mode": 1}]})

        await self.coordinator.async_request_refresh()
