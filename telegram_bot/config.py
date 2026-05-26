"""
config.py — Configuração global do bot.
Lê variáveis de ambiente ou ficheiro .env (via python-dotenv).
"""
import os
try:
    from dotenv import load_dotenv
    load_dotenv(os.path.join(os.path.dirname(__file__), ".env"))
except ImportError:
    pass  # python-dotenv opcional; pode usar variável de ambiente directamente

# Token do BotFather
TELEGRAM_TOKEN = os.getenv("TELEGRAM_TOKEN", "SEU_TOKEN_AQUI")

# Ficheiro de registo de dispositivos (cada dispositivo = código de acesso + IP + opções MQTT)
DEVICES_FILE = os.path.join(os.path.dirname(__file__), "devices.json")

# Ficheiro de sessões persistentes (chat_id → device_code)
SESSIONS_FILE = os.path.join(os.path.dirname(__file__), "sessions.json")

# Timeout HTTP (segundos)
HTTP_TIMEOUT = 5

# Intervalo de polling HTTP quando não há MQTT (segundos)
HTTP_POLL_INTERVAL = 10

# Alertas: temperatura máxima da água antes de notificar (°C)
ALERT_TEMP_WATER_MAX = 75.0

# Alertas: só notificar se o estado mudar (evita spam)
ALERT_DEDUP = True
