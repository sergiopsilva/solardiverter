"""
bot/handlers.py — Handlers de comandos e callbacks do bot.
"""
import logging
from telegram import Update
from telegram.ext import ContextTypes
from devices import get_session
from transport import get_transport
from bot.dashboard import format_state, main_keyboard, boost_duration_keyboard

log = logging.getLogger(__name__)


def _require_auth(func):
    """Decorador: verifica se o utilizador tem sessão activa."""
    async def wrapper(update: Update, ctx: ContextTypes.DEFAULT_TYPE):
        chat_id = update.effective_chat.id
        device = get_session(chat_id)
        if not device:
            msg = update.message or (update.callback_query and update.callback_query.message)
            if msg:
                await msg.reply_text(
                    "🔒 Não autenticado. Use /start para introduzir o código de acesso."
                )
            return
        return await func(update, ctx, device)
    return wrapper


@_require_auth
async def cmd_dashboard(update: Update, ctx: ContextTypes.DEFAULT_TYPE, device: dict):
    transport = get_transport(device)
    state = await transport.get_state()
    if state is None:
        await update.message.reply_text("⚠️ Dispositivo indisponível.")
        return
    text = format_state(state, device["name"])
    kb = main_keyboard(state)
    await update.message.reply_text(text, parse_mode="Markdown", reply_markup=kb)


async def callback_handler(update: Update, ctx: ContextTypes.DEFAULT_TYPE):
    query = update.callback_query
    await query.answer()

    chat_id = update.effective_chat.id
    device = get_session(chat_id)
    if not device:
        await query.edit_message_text("🔒 Sessão expirada. Use /start.")
        return

    transport = get_transport(device)
    data = query.data

    # ── Refresh ────────────────────────────────────────────────────────────────
    if data == "refresh":
        state = await transport.get_state()
        if state is None:
            await query.edit_message_text("⚠️ Dispositivo indisponível.")
            return
        text = format_state(state, device["name"])
        kb = main_keyboard(state)
        await query.edit_message_text(text, parse_mode="Markdown", reply_markup=kb)
        return

    # ── Modo ──────────────────────────────────────────────────────────────────
    if data.startswith("mode:"):
        mode = data.split(":")[1]
        ok = await transport.set_mode(mode)
        if not ok:
            await query.answer("❌ Falha ao definir modo.", show_alert=True)
            return
        # Actualiza dashboard
        state = await transport.get_state()
        if state:
            text = format_state(state, device["name"])
            kb = main_keyboard(state)
            await query.edit_message_text(text, parse_mode="Markdown", reply_markup=kb)
        return

    # ── Boost: menu de duração ────────────────────────────────────────────────
    if data == "boost:menu":
        await query.edit_message_reply_markup(reply_markup=boost_duration_keyboard())
        return

    if data == "boost:menu_cancel":
        # Volta ao dashboard sem alterar nada
        state = await transport.get_state()
        if state:
            text = format_state(state, device["name"])
            kb = main_keyboard(state)
            await query.edit_message_text(text, parse_mode="Markdown", reply_markup=kb)
        return

    # ── Boost: iniciar ────────────────────────────────────────────────────────
    if data.startswith("boost:start:"):
        parts = data.split(":")
        duration_min = int(parts[2])
        duty_pct = int(parts[3]) if len(parts) > 3 else 100
        ok = await transport.set_boost(duration_min, duty_pct)
        if not ok:
            await query.answer("❌ Falha ao activar boost.", show_alert=True)
            return
        state = await transport.get_state()
        if state:
            text = format_state(state, device["name"])
            kb = main_keyboard(state)
            await query.edit_message_text(text, parse_mode="Markdown", reply_markup=kb)
        return

    # ── Boost: cancelar ──────────────────────────────────────────────────────
    if data == "boost:cancel":
        ok = await transport.set_boost(0)
        if not ok:
            await query.answer("❌ Falha ao cancelar boost.", show_alert=True)
            return
        state = await transport.get_state()
        if state:
            text = format_state(state, device["name"])
            kb = main_keyboard(state)
            await query.edit_message_text(text, parse_mode="Markdown", reply_markup=kb)
        return

    log.warning("Callback desconhecido: %s", data)


@_require_auth
async def cmd_status(update: Update, ctx: ContextTypes.DEFAULT_TYPE, device: dict):
    """Comando /status — texto simples sem teclado, útil para clientes sem MQTT."""
    transport = get_transport(device)
    state = await transport.get_state()
    if state is None:
        await update.message.reply_text("⚠️ Dispositivo indisponível.")
        return
    await update.message.reply_text(
        format_state(state, device["name"]), parse_mode="Markdown"
    )


@_require_auth
async def cmd_restart(update: Update, ctx: ContextTypes.DEFAULT_TYPE, device: dict):
    """Comando /restart — reinicia o dispositivo (apenas HTTP)."""
    transport = get_transport(device)
    ok = await transport.restart()
    if ok:
        await update.message.reply_text("🔁 Dispositivo a reiniciar...")
    else:
        await update.message.reply_text(
            "⚠️ Reinício não suportado neste modo de transporte (use HTTP)."
        )
