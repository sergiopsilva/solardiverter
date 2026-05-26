"""
bot/dashboard.py — Formata o estado e constrói o teclado inline.
"""
from telegram import InlineKeyboardButton, InlineKeyboardMarkup


def format_state(state: dict, device_name: str) -> str:
    """Formata o estado do dispositivo em texto Markdown para o Telegram."""
    mode = state.get("mode", "?")
    boost = state.get("boost", "OFF")

    mode_icon = {"OFF": "⛔", "AUTO": "🔄", "MANUAL": "🔧"}.get(mode, "❓")
    boost_icon = "🔥" if boost == "ON" else ""

    lines = [
        f"📟 *{device_name}*",
        "",
        f"⚡ Potência solar:  *{_w(state.get('solar_power'))}*",
        f"🏠 Casa:            *{_w(state.get('house_power'))}*",
        f"🔌 Rede:            *{_w(state.get('grid_power'))}*",
    ]

    batt = state.get("battery_soc")
    if batt is not None:
        lines.append(f"🔋 Bateria:         *{batt:.0f}%*")

    lines += [
        "",
        f"💧 Água:            *{_temp(state.get('temp_water'))}*",
        f"🌡️ Triác:           *{_temp(state.get('temp_triac'))}*",
        "",
        f"🎛️ Modo:            {mode_icon} *{mode}*",
        f"⚙️ PWM:             *{state.get('pwm_duty', 0):.0f}%*",
    ]

    if boost == "ON":
        remaining = state.get("boost_remaining", 0)
        dur = state.get("boost_duration", 0)
        pwr = state.get("boost_power", 100)
        lines.append(
            f"{boost_icon} Boost:  *{pwr}%* | {_time_remaining(remaining)}"
        )

    energy = state.get("energy_today")
    if energy is not None:
        lines += ["", f"📊 Energia hoje:    *{energy:.2f} kWh*"]

    uptime = state.get("uptime_formatted")
    if uptime:
        lines.append(f"⏱️ Uptime:          *{uptime}*")

    ip = state.get("ip_address")
    rssi = state.get("wifi_rssi")
    if ip:
        lines.append(f"🌐 IP:              `{ip}`  ({rssi} dBm)")

    return "\n".join(lines)


def main_keyboard(state: dict) -> InlineKeyboardMarkup:
    """Teclado principal: modos + boost."""
    mode = state.get("mode", "OFF")
    boost = state.get("boost", "OFF")

    # Botões de modo
    mode_row = [
        InlineKeyboardButton(
            "⛔ OFF" + (" ✓" if mode == "OFF" else ""),
            callback_data="mode:OFF",
        ),
        InlineKeyboardButton(
            "🔄 AUTO" + (" ✓" if mode == "AUTO" else ""),
            callback_data="mode:AUTO",
        ),
        InlineKeyboardButton(
            "🔧 MANUAL" + (" ✓" if mode == "MANUAL" else ""),
            callback_data="mode:MANUAL",
        ),
    ]

    # Botão boost
    if boost == "ON":
        boost_btn = InlineKeyboardButton("🔥 Parar Boost", callback_data="boost:cancel")
    else:
        boost_btn = InlineKeyboardButton("🔥 Iniciar Boost", callback_data="boost:menu")

    # Botão de actualizar
    refresh_btn = InlineKeyboardButton("🔄 Actualizar", callback_data="refresh")

    return InlineKeyboardMarkup([
        mode_row,
        [boost_btn],
        [refresh_btn],
    ])


def boost_duration_keyboard() -> InlineKeyboardMarkup:
    """Teclado para escolher duração do boost."""
    durations = [30, 60, 90, 120, 180, 240]
    rows = []
    row = []
    for d in durations:
        row.append(InlineKeyboardButton(f"{d} min", callback_data=f"boost:start:{d}:100"))
        if len(row) == 3:
            rows.append(row)
            row = []
    if row:
        rows.append(row)
    rows.append([InlineKeyboardButton("❌ Cancelar", callback_data="boost:menu_cancel")])
    return InlineKeyboardMarkup(rows)


# ── Helpers ────────────────────────────────────────────────────────────────────

def _w(val) -> str:
    if val is None:
        return "—"
    return f"{int(val)} W"


def _temp(val) -> str:
    if val is None or val == 0:
        return "—"
    return f"{val:.1f} °C"


def _time_remaining(seconds: int) -> str:
    if seconds <= 0:
        return "a terminar..."
    h = seconds // 3600
    m = (seconds % 3600) // 60
    s = seconds % 60
    if h:
        return f"{h}h {m:02d}m"
    if m:
        return f"{m}m {s:02d}s"
    return f"{s}s"
