"""Config flow for SolarDiverter integration."""
from __future__ import annotations

import asyncio
import logging

import aiohttp
import voluptuous as vol

from homeassistant import config_entries
from homeassistant.helpers.aiohttp_client import async_get_clientsession

from .const import (
    CONF_HOST,
    CONF_PASSWORD,
    CONF_PORT,
    CONF_USERNAME,
    DEFAULT_PORT,
    DEFAULT_USERNAME,
    DOMAIN,
)

_LOGGER = logging.getLogger(__name__)

STEP_USER_SCHEMA = vol.Schema(
    {
        vol.Required(CONF_HOST): str,
        vol.Optional(CONF_PORT, default=DEFAULT_PORT): int,
        vol.Optional(CONF_USERNAME, default=DEFAULT_USERNAME): str,
        vol.Optional(CONF_PASSWORD, default=""): str,
    }
)


async def _test_connection(hass, host: str, port: int, username: str, password: str) -> str | None:
    """Try to connect to the device. Returns None on success, error key on failure."""
    session = async_get_clientsession(hass)
    url = f"http://{host}:{port}/status"
    auth = aiohttp.BasicAuth(username, password) if username and password else None
    try:
        async with asyncio.timeout(8):
            async with session.get(url, auth=auth) as resp:
                if resp.status == 401:
                    return "invalid_auth"
                if resp.status != 200:
                    return "cannot_connect"
                data = await resp.json(content_type=None)
                if "solar_power" not in data:
                    return "not_solar_diverter"
    except TimeoutError:
        return "cannot_connect"
    except aiohttp.ClientError:
        return "cannot_connect"
    return None


class SolarDiverterConfigFlow(config_entries.ConfigFlow, domain=DOMAIN):
    """Handle a config flow for SolarDiverter."""

    VERSION = 1

    async def async_step_user(self, user_input=None):
        errors = {}

        if user_input is not None:
            host = user_input[CONF_HOST].strip()
            port = user_input[CONF_PORT]
            username = user_input.get(CONF_USERNAME, "").strip()
            password = user_input.get(CONF_PASSWORD, "")

            await self.async_set_unique_id(f"{host}:{port}")
            self._abort_if_unique_id_configured()

            error = await _test_connection(self.hass, host, port, username, password)
            if error is None:
                return self.async_create_entry(
                    title=f"SolarDiverter ({host})",
                    data={
                        CONF_HOST: host,
                        CONF_PORT: port,
                        CONF_USERNAME: username,
                        CONF_PASSWORD: password,
                    },
                )
            errors["base"] = error

        return self.async_show_form(
            step_id="user",
            data_schema=STEP_USER_SCHEMA,
            errors=errors,
        )

    async def async_step_reauth(self, entry_data):
        """Re-authenticate."""
        return await self.async_step_user()
