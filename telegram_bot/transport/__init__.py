"""
transport/__init__.py — Factory: devolve o transporte adequado ao dispositivo.
"""
from .base import DeviceTransport
from .http_transport import HTTPTransport
from .mqtt_transport import MQTTTransport


def get_transport(device: dict) -> DeviceTransport:
    """
    Selecciona o transporte de acordo com o campo 'transport' do dispositivo:
      - "http"  → HTTPTransport (sempre HTTP, mesmo que haja broker configurado)
      - "mqtt"  → MQTTTransport
      - "auto"  → MQTT se broker definido, senão HTTP
    """
    mode = device.get("transport", "auto").lower()
    if mode == "http":
        return HTTPTransport(device)
    if mode == "mqtt":
        return MQTTTransport(device)
    # auto
    if device.get("mqtt_broker"):
        return MQTTTransport(device)
    return HTTPTransport(device)
