"""
devices.py — Registo de dispositivos e sessões de utilizadores.
"""
import json
import os
from typing import Optional
from config import DEVICES_FILE, SESSIONS_FILE


def load_devices() -> list[dict]:
    with open(DEVICES_FILE, "r", encoding="utf-8") as f:
        return json.load(f)


def get_device_by_code(code: str) -> Optional[dict]:
    """Devolve a config do dispositivo para o código de acesso dado (case-insensitive)."""
    code = code.strip().upper()
    for d in load_devices():
        if d["code"].upper() == code:
            return d
    return None


# ── Sessões ────────────────────────────────────────────────────────────────────

def _load_sessions() -> dict:
    if not os.path.exists(SESSIONS_FILE):
        return {}
    with open(SESSIONS_FILE, "r", encoding="utf-8") as f:
        return json.load(f)


def _save_sessions(sessions: dict) -> None:
    with open(SESSIONS_FILE, "w", encoding="utf-8") as f:
        json.dump(sessions, f, indent=2)


def get_session(chat_id: int) -> Optional[dict]:
    """Devolve a config do dispositivo associado a este chat_id, ou None."""
    sessions = _load_sessions()
    code = sessions.get(str(chat_id))
    if code:
        return get_device_by_code(code)
    return None


def set_session(chat_id: int, code: str) -> None:
    sessions = _load_sessions()
    sessions[str(chat_id)] = code.strip().upper()
    _save_sessions(sessions)


def clear_session(chat_id: int) -> None:
    sessions = _load_sessions()
    sessions.pop(str(chat_id), None)
    _save_sessions(sessions)
