"""Constants for the SolarDiverter integration."""
from datetime import timedelta

DOMAIN = "solar_diverter"
DEFAULT_PORT = 80
DEFAULT_USERNAME = "admin"
DEFAULT_SCAN_INTERVAL = timedelta(seconds=30)

CONF_HOST = "host"
CONF_PORT = "port"
CONF_USERNAME = "username"
CONF_PASSWORD = "password"

PLATFORMS = ["sensor", "select", "number", "button"]
