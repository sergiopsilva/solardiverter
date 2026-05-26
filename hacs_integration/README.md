# SolarDiverter — Home Assistant Integration

[![hacs_badge](https://img.shields.io/badge/HACS-Custom-orange.svg)](https://github.com/hacs/integration)

Integração para o [SolarDiverter PRO](https://github.com/your-user/solar-diverter) — controlador de desvio de energia solar baseado em ESP32.

## Sensores disponíveis

| Sensor | Unidade | Descrição |
|---|---|---|
| Solar Power | W | Produção solar total |
| Grid Power | W | Potência da rede (negativo = exportação) |
| Excess Power | W | Excesso disponível para desvio |
| Diverted Load Power | W | Potência desviada para a carga |
| House Power | W | Consumo da casa |
| Battery Power | W | Potência da bateria |
| Battery SOC | % | Estado de carga da bateria |
| PWM Duty | % | Duty cycle do TRIAC/SSR |
| Water Temperature | °C | Temperatura da água |
| Triac Temperature | °C | Temperatura do TRIAC |
| Ambient Temperature | °C | Temperatura ambiente |
| Energy Diverted Today | kWh | Energia desviada hoje |
| Extra sensors (temp_extra 1-5) | °C | Sensores DS18B20 adicionais |

## Instalação via HACS

1. No HACS, clica em **Integrações** → **⋮** → **Repositórios personalizados**
2. Adiciona o URL: `https://github.com/your-user/ha-solar-diverter`
3. Categoria: **Integration**
4. Instala e reinicia o Home Assistant
5. Vai a **Definições → Dispositivos e Serviços → Adicionar integração**
6. Pesquisa por **SolarDiverter** e segue o assistente

## Configuração

| Campo | Valor |
|---|---|
| IP / Hostname | IP local do ESP32 (ex: `192.168.1.159`) |
| Porta | `80` (padrão) |
| Utilizador | `admin` (se a autenticação estiver ativa) |
| Palavra-passe | Palavra-passe configurada no dispositivo |

Se a autenticação estiver desativada no SolarDiverter, deixa os campos utilizador/password em branco.

## Intervalo de atualização

Os dados são atualizados a cada **30 segundos** (polling local).
