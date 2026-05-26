"""DataUpdateCoordinator for SolarDiverter."""
import asyncio
import logging

from homeassistant.core import HomeAssistant
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.helpers.update_coordinator import DataUpdateCoordinator, UpdateFailed

from .const import DEFAULT_SCAN_INTERVAL, DOMAIN

_LOGGER = logging.getLogger(__name__)


class SolarDiverterCoordinator(DataUpdateCoordinator):
    """Fetch data from SolarDiverter device."""

    def __init__(
        self,
        hass: HomeAssistant,
        host: str,
        port: int,
        username: str,
        password: str,
    ) -> None:
        super().__init__(
            hass,
            _LOGGER,
            name=DOMAIN,
            update_interval=DEFAULT_SCAN_INTERVAL,
        )
        self.host = host
        self.port = port
        self._username = username
        self._password = password
        self._base_url = f"http://{host}:{port}"
        self._auth = None
        if username and password:
            import aiohttp
            self._auth = aiohttp.BasicAuth(username, password)

    async def _async_update_data(self) -> dict:
        """Fetch status, config and energy data from the device."""
        session = async_get_clientsession(self.hass)
        try:
            async with asyncio.timeout(15):
                status = await self._fetch(session, "/status")
                try:
                    config = await self._fetch(session, "/config")
                except Exception:  # noqa: BLE001
                    config = {}
                try:
                    energy = await self._fetch(session, "/api/energy_history")
                except Exception:  # noqa: BLE001
                    energy = {}
                # Merge: status top-level + config fields merged in (config keys
                # prefixed with 'cfg_' to avoid collisions), but pwm_channels kept as-is.
                merged = {**status, **energy}
                if "pwm_channels" in config:
                    merged["pwm_channels"] = config["pwm_channels"]
                return merged
        except TimeoutError as err:
            raise UpdateFailed(f"Timeout connecting to {self._base_url}") from err
        except Exception as err:  # noqa: BLE001
            raise UpdateFailed(f"Error communicating with {self._base_url}: {err}") from err

    async def _fetch(self, session, path: str) -> dict:
        url = f"{self._base_url}{path}"
        async with session.get(
            url, auth=self._auth, timeout=None
        ) as resp:
            resp.raise_for_status()
            return await resp.json(content_type=None)
