"""
main.py — Entry point do SolarDiverter PRO Telegram Bot.

Instala:
    pip install python-telegram-bot[job-queue] aiohttp paho-mqtt

Executa:
    TELEGRAM_TOKEN=xxx python main.py
"""
import logging
import sys
import os

from telegram import BotCommand
from telegram.ext import (
    Application,
    CallbackQueryHandler,
    CommandHandler,
    ConversationHandler,
    MessageHandler,
    filters,
)

from config import TELEGRAM_TOKEN
from bot.auth import cmd_start, handle_code, cmd_logout, cancel, WAITING_CODE
from bot.handlers import cmd_dashboard, cmd_status, cmd_restart, callback_handler

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s [%(levelname)s] %(name)s: %(message)s",
    handlers=[logging.StreamHandler(sys.stdout)],
)
log = logging.getLogger(__name__)


async def post_init(app):
    await app.bot.set_my_commands([
        BotCommand("start",     "Autenticar / ligar ao dispositivo"),
        BotCommand("dashboard", "Painel de controlo"),
        BotCommand("status",    "Estado actual (texto simples)"),
        BotCommand("restart",   "Reiniciar dispositivo"),
        BotCommand("logout",    "Terminar sessão"),
    ])


def main():
    if TELEGRAM_TOKEN == "SEU_TOKEN_AQUI":
        log.error("Defina a variável de ambiente TELEGRAM_TOKEN antes de executar o bot.")
        sys.exit(1)

    app = (
        Application.builder()
        .token(TELEGRAM_TOKEN)
        .post_init(post_init)
        .build()
    )

    # ── Autenticação (ConversationHandler) ────────────────────────────────────
    conv = ConversationHandler(
        entry_points=[CommandHandler("start", cmd_start)],
        states={
            WAITING_CODE: [
                MessageHandler(filters.TEXT & ~filters.COMMAND, handle_code)
            ],
        },
        fallbacks=[CommandHandler("cancel", cancel)],
        per_user=True,
    )
    app.add_handler(conv)

    # ── Comandos ──────────────────────────────────────────────────────────────
    app.add_handler(CommandHandler("dashboard", cmd_dashboard))
    app.add_handler(CommandHandler("status",    cmd_status))
    app.add_handler(CommandHandler("restart",   cmd_restart))
    app.add_handler(CommandHandler("logout",    cmd_logout))

    # ── Callbacks de teclado inline ───────────────────────────────────────────
    app.add_handler(CallbackQueryHandler(callback_handler))

    log.info("Bot a iniciar...")
    app.run_polling(allowed_updates=["message", "callback_query"])


if __name__ == "__main__":
    main()
