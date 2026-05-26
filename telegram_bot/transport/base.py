"""
transport/base.py — Interface abstracta de transporte.
Implementada por HTTPTransport e MQTTTransport.
"""
from abc import ABC, abstractmethod
from typing import Optional


class DeviceTransport(ABC):
    """Camada de comunicação com um SolarDiverter PRO."""

    @abstractmethod
    async def get_state(self) -> Optional[dict]:
        """Devolve o estado actual do dispositivo como dict, ou None se indisponível."""

    @abstractmethod
    async def set_mode(self, mode: str) -> bool:
        """Define o modo de operação: 'OFF', 'AUTO' ou 'MANUAL'. Devolve True se OK."""

    @abstractmethod
    async def set_boost(self, duration_min: int, duty_pct: int = 100) -> bool:
        """Activa boost (duration_min > 0) ou cancela (duration_min == 0). Devolve True se OK."""

    @abstractmethod
    async def set_manual_duty(self, duty_pct: int) -> bool:
        """Define potência manual em % (0–100). Devolve True se OK."""

    @abstractmethod
    async def restart(self) -> bool:
        """Reinicia o dispositivo. Devolve True se OK."""
