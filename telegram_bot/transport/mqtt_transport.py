"""
transport/mqtt_transport.py — Transporte MQTT (paho-mqtt async wrapper).
Subscreve o tópico state para leitura e publica nos tópicos /set para comandos.
"""
import asyncio
import json
import logging
import threading
from typing import Optional
import paho.mqtt.client as mqtt
from .base import DeviceTransport

log = logging.getLogger(__name__)

_SUBSCRIBE_TIMEOUT = 4.0  # segundos para aguardar mensagem de estado


class MQTTTransport(DeviceTransport):
    """Comunica via MQTT. Requer broker acessível."""

    def __init__(self, device: dict):
        self.device_id = device["device_id"]
        self.broker = device["mqtt_broker"]
        self.port = int(device.get("mqtt_port", 1883))
        self.user = device.get("mqtt_user", "")
        self.password = device.get("mqtt_pass", "")
        self._base = f"solardiverter/{self.device_id}"

    def _build_client(self) -> mqtt.Client:
        client = mqtt.Client(
            client_id=f"tgbot_{self.device_id}_{id(self)}",
            clean_session=True,
            protocol=mqtt.MQTTv311,
        )
        if self.user:
            client.username_pw_set(self.user, self.password)
        return client

    async def _publish(self, subtopic: str, payload: str) -> bool:
        """Conecta, publica, desliga. Thread-safe via executor."""
        loop = asyncio.get_event_loop()
        return await loop.run_in_executor(None, self._sync_publish, subtopic, payload)

    def _sync_publish(self, subtopic: str, payload: str) -> bool:
        client = self._build_client()
        try:
            result = client.connect(self.broker, self.port, keepalive=10)
            if result != mqtt.MQTT_ERR_SUCCESS:
                log.warning("MQTT connect falhou: %d", result)
                return False
            client.loop_start()
            info = client.publish(f"{self._base}/{subtopic}", payload, qos=1)
            info.wait_for_publish(timeout=3.0)
            client.loop_stop()
            client.disconnect()
            return info.rc == mqtt.MQTT_ERR_SUCCESS
        except Exception as exc:
            log.warning("MQTT publish %s falhou: %s", subtopic, exc)
            return False
        finally:
            try:
                client.loop_stop()
            except Exception:
                pass

    async def get_state(self) -> Optional[dict]:
        """Subscreve state e aguarda uma mensagem."""
        loop = asyncio.get_event_loop()
        return await loop.run_in_executor(None, self._sync_get_state)

    def _sync_get_state(self) -> Optional[dict]:
        result: list[Optional[dict]] = [None]
        event = threading.Event()

        def on_connect(client, userdata, flags, rc):
            if rc == 0:
                client.subscribe(f"{self._base}/state")

        def on_message(client, userdata, msg):
            try:
                result[0] = json.loads(msg.payload.decode())
            except Exception:
                pass
            event.set()

        client = self._build_client()
        client.on_connect = on_connect
        client.on_message = on_message
        try:
            client.connect(self.broker, self.port, keepalive=10)
            client.loop_start()
            event.wait(timeout=_SUBSCRIBE_TIMEOUT)
            client.loop_stop()
            client.disconnect()
        except Exception as exc:
            log.warning("MQTT get_state falhou: %s", exc)
        return result[0]

    # ── Interface ──────────────────────────────────────────────────────────────

    async def get_state(self) -> Optional[dict]:
        loop = asyncio.get_event_loop()
        return await loop.run_in_executor(None, self._sync_get_state)

    async def set_mode(self, mode: str) -> bool:
        return await self._publish("mode/set", mode)

    async def set_boost(self, duration_min: int, duty_pct: int = 100) -> bool:
        if duration_min <= 0:
            return await self._publish("boost/set", "OFF")
        payload = json.dumps({"duration_min": duration_min, "duty_pct": duty_pct})
        return await self._publish("boost/set", payload)

    async def set_manual_duty(self, duty_pct: int) -> bool:
        return await self._publish("manual_duty/set", str(duty_pct))

    async def restart(self) -> bool:
        # MQTT não tem restart nativo — usa fallback vazio (não suportado por MQTT)
        log.warning("restart via MQTT não suportado; use HTTP")
        return False
