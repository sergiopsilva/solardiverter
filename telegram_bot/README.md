# SolarDiverter PRO — Telegram Bot

Bot multi-dispositivo para controlo do SolarDiverter PRO via Telegram.  
Funciona com **MQTT** ou **HTTP puro** (sem broker).

## Estrutura

```
telegram_bot/
├── main.py                  ← entry point
├── config.py                ← configuração (lê TELEGRAM_TOKEN do env)
├── devices.py               ← registo de dispositivos + sessões
├── devices.json             ← base de dados de dispositivos (editar manualmente)
├── sessions.json            ← criado automaticamente (chat_id → código)
├── requirements.txt
├── transport/
│   ├── __init__.py          ← factory: get_transport(device)
│   ├── base.py              ← interface abstracta
│   ├── http_transport.py    ← HTTP local (sem MQTT)
│   └── mqtt_transport.py    ← MQTT via broker
└── bot/
    ├── auth.py              ← /start + código de acesso
    ├── dashboard.py         ← formatar estado + teclado inline
    └── handlers.py          ← /dashboard, /status, /restart, callbacks
```

## Instalação

```bash
cd telegram_bot
pip install -r requirements.txt
```

## Configuração

### 1. Token do bot
Crie um bot no [@BotFather](https://t.me/BotFather) e copie o token.

```bash
# Linux/Mac
export TELEGRAM_TOKEN="1234567890:ABCdef..."

# Windows PowerShell
$env:TELEGRAM_TOKEN = "1234567890:ABCdef..."
```

### 2. `devices.json` — registo de dispositivos

Cada entrada tem:

| Campo | Descrição |
|---|---|
| `code` | Código de acesso que o cliente introduz (string única, maiúsculas recomendadas) |
| `name` | Nome amigável mostrado no bot |
| `device_id` | ID do ESP32 (MAC sem dois-pontos, minúsculas) |
| `ip` | IP local do dispositivo |
| `transport` | `"auto"`, `"mqtt"` ou `"http"` |
| `mqtt_broker` | IP do broker MQTT (deixar vazio para HTTP puro) |
| `mqtt_port` | Porta MQTT (default 1883) |
| `http_user` / `http_pass` | Credenciais HTTP Basic Auth (se configurado no dispositivo) |

**Exemplo — dispositivo com MQTT:**
```json
{
  "code": "SOLAR1234",
  "name": "Casa Sérgio",
  "device_id": "50db7bd6eb4c",
  "ip": "192.168.1.100",
  "transport": "auto",
  "mqtt_broker": "192.168.1.10",
  "mqtt_port": 1883,
  "mqtt_user": "",
  "mqtt_pass": "",
  "http_user": "",
  "http_pass": ""
}
```

**Exemplo — dispositivo HTTP puro (sem MQTT):**
```json
{
  "code": "SOLAR5678",
  "name": "Casa Cliente 2",
  "device_id": "aabbccddeeff",
  "ip": "192.168.2.100",
  "transport": "http",
  "mqtt_broker": "",
  "mqtt_port": 1883,
  "mqtt_user": "",
  "mqtt_pass": "",
  "http_user": "",
  "http_pass": ""
}
```

## Execução

```bash
python main.py
```

## Comandos disponíveis

| Comando | Descrição |
|---|---|
| `/start` | Autenticar com código de acesso |
| `/dashboard` | Painel de controlo com teclado inline |
| `/status` | Estado actual em texto (sem teclado) |
| `/restart` | Reiniciar o dispositivo (apenas HTTP) |
| `/logout` | Terminar sessão |

## Segurança

- Cada `chat_id` só tem acesso ao dispositivo associado ao seu código.
- Os códigos são case-insensitive.
- As sessões são persistidas em `sessions.json`.
- Para revogar um cliente: remova ou altere o `code` em `devices.json` e apague a entrada em `sessions.json`.

## Transporte: MQTT vs HTTP

| Funcionalidade | MQTT | HTTP |
|---|---|---|
| Ler estado | ✅ Subscreve `/state` | ✅ `GET /status` |
| Mudar modo | ✅ `mode/set` | ✅ `POST /config` |
| Boost | ✅ `boost/set` | ✅ `POST /api/boost` |
| PWM manual | ✅ `manual_duty/set` | ✅ `POST /config` |
| Restart | ❌ | ✅ `POST /restart` |
| Tempo real | ✅ | ❌ (polling manual) |

## Notas

- O bot requer acesso de rede ao dispositivo (mesmo IP que o telefone usaria para abrir a UI web).
- Se o bot correr num servidor externo (VPS), o dispositivo precisa de ser acessível por IP público ou via túnel (ngrok, tailscale, etc.).
- Para MQTT remoto, o broker tem de ser acessível pelo servidor do bot.
