"""
bot/auth.py — Fluxo de autenticação por código de acesso.
"""
from telegram import Update
from telegram.ext import ContextTypes, ConversationHandler
from devices import get_device_by_code, get_session, set_session, clear_session

WAITING_CODE = 1  # estado da ConversationHandler


async def cmd_start(update: Update, ctx: ContextTypes.DEFAULT_TYPE) -> int:
    chat_id = update.effective_chat.id
    device = get_session(chat_id)
    if device:
        await update.message.reply_text(
            f"✅ Já autenticado: *{device['name']}*\n"
            "Use /dashboard para ver o estado ou /logout para sair.",
            parse_mode="Markdown",
        )
        return ConversationHandler.END

    await update.message.reply_text(
        "👋 Bem-vindo ao *SolarDiverter PRO Bot*!\n\n"
        "Introduza o seu código de acesso para ligar ao seu dispositivo:",
        parse_mode="Markdown",
    )
    return WAITING_CODE


async def handle_code(update: Update, ctx: ContextTypes.DEFAULT_TYPE) -> int:
    chat_id = update.effective_chat.id
    code = (update.message.text or "").strip()
    device = get_device_by_code(code)

    if not device:
        await update.message.reply_text(
            "❌ Código inválido. Tente novamente ou contacte o administrador."
        )
        return WAITING_CODE  # pede novamente

    set_session(chat_id, code)
    await update.message.reply_text(
        f"✅ Autenticado com sucesso!\n"
        f"Dispositivo: *{device['name']}*\n\n"
        "Use /dashboard para ver o painel de controlo.",
        parse_mode="Markdown",
    )
    return ConversationHandler.END


async def cmd_logout(update: Update, ctx: ContextTypes.DEFAULT_TYPE) -> None:
    chat_id = update.effective_chat.id
    clear_session(chat_id)
    await update.message.reply_text("👋 Sessão terminada. Use /start para autenticar novamente.")


async def cancel(update: Update, ctx: ContextTypes.DEFAULT_TYPE) -> int:
    await update.message.reply_text("❌ Autenticação cancelada.")
    return ConversationHandler.END
