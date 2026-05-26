"""
transport/http_transport.py — Transporte HTTP puro (sem MQTT).
Usa aiohttp para comunicação assíncrona com o SolarDiverter PRO.
"""
import asyncio
import logging
import aiohttp
from typing import Optional
from .base import DeviceTransport
from config import HTTP_TIMEOUT

log = logging.getLogger(__name__)


class HTTPTransport(DeviceTransport):
    """Comunica com o dispositivo via HTTP local (não requer broker MQTT)."""

    def __init__(self, device: dict):
        self.ip = device["ip"]
        self.user = device.get("http_user", "")
        self.password = device.get("http_pass", "")
        self._base = f"http://{self.ip}"
        self._auth = (
            aiohttp.BasicAuth(self.user, self.password)
            if self.user
            else None
        )

    async def _get(self, path: str) -> Optional[dict]:
        try:
            async with aiohttp.ClientSession() as session:
                async with session.get(
                    f"{self._base}{path}",
                    auth=self._auth,
                    timeout=aiohttp.ClientTimeout(total=HTTP_TIMEOUT),
                ) as resp:
                    if resp.status == 200:
                        return await resp.json()
        except Exception as exc:
            log.warning("HTTP GET %s falhou: %s", path, exc)
        return None

    async def _post(self, path: str, payload: dict) -> bool:
        try:
            async with aiohttp.ClientSession() as session:
                async with session.post(
                    f"{self._base}{path}",
                    json=payload,
                    auth=self._auth,
                    timeout=aiohttp.ClientTimeout(total=HTTP_TIMEOUT),
                ) as resp:
                    ok = resp.status == 200
                    if not ok:
                        body = await resp.text()
                        log.warning("HTTP POST %s → %d: %s", path, resp.status, body)
                    return ok
        except Exception as exc:
            log.warning("HTTP POST %s falhou: %s", path, exc)
        return False

    # ── Interface ──────────────────────────────────────────────────────────────

    async def get_state(self) -> Optional[dict]:
        return await self._get("/status")

    async def set_mode(self, mode: str) -> bool:
        # Usa POST /config com apenas o campo pwm.mode
        return await self._post("/config", {"pwm": {"mode": mode}})

    async def set_boost(self, duration_min: int, duty_pct: int = 100) -> bool:
        return await self._post("/api/boost", {
            "duration_min": duration_min,
            "duty_pct": duty_pct,
        })

    async def set_manual_duty(self, duty_pct: int) -> bool:
        return await self._post("/config", {"pwm": {"manual_duty": duty_pct}})

    async def restart(self) -> bool:
        return await self._post("/restart", {})
