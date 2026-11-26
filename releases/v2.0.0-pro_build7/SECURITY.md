# 🔐 Segurança — SolarDiverter PRO v2.0

Documento de referência do modelo de segurança do firmware (v2.0.0-pro, build 47+).

## Proteções implementadas (v2.0)

| Proteção | Detalhe |
|---|---|
| **CSRF** | Todos os POSTs (`/config`, `/restart`, `/factory_reset`, `/activate`, `/api/boost`, scanner, `/config/import`) exigem o header `X-SolarDiverter: 1`. **Exceção (build 6)**: `/update` e `/update-spiffs` ficam isentos — um formulário cross-site não consegue forjar os bytes de um ficheiro (upload-CSRF não é praticável) e a isenção permite bootstrap remoto de UIs antigas (pré-v2.0) via DNS. |
| **Rate limiting** | Máx. 25 pedidos/segundo (janela 1s) em todos os endpoints autenticados; bloqueio de 5s (HTTP 429) em excesso. |
| **Anti brute-force** | Atraso de 2s por falha de login + lockout de 25s após 3 falhas (janela de 5 min), HTTP 429. |
| **OTA seguro** | Com **auth ativa**, OTA exige as credenciais Basic + verificação de integridade MD5 (`X-MD5`) enviado pela UI. **Exceção (build 6)**: com auth **desativada**, o upload é permitido (comportamento pré-v2.0) para permitir bootstrap remoto de UIs antigas. POST sem ficheiro já não reinicia o dispositivo. |
| **Validação de credenciais** | Password de autenticação com mínimo de 8 caracteres; não é possível ativar auth sem password. |
| **Sanitização de input** | Campos de texto renderizados na UI (device_name, nomes de canais/sensores, duckdns subdomain, ntp_server) são sanitizados contra XSS. |
| **AP de setup protegido** | O AP "SolarDiverter-Setup" usa WPA2 com password `solardiverter` (ver abaixo). |
| **Configuração de WiFi** | `/setup_config` só é aceite em modo SETUP (AP); em modo normal as credenciais mudam-se via `/config` autenticado. |
| **Segredos mascarados** | GET `/config` e `/api/logs` nunca expõem passwords; o dump de debug do `config.json` no boot imprime os segredos como `********`. |
| **Sem credenciais hard-coded** | Auth vem desativada com password vazia; a UI obriga a definir password ao ativar. |

## AP de setup (password por omissão)

- SSID: `SolarDiverter-Setup`
- Password: **`solardiverter`**

É uma password universal documentada (necessária para a instalação inicial). Recomenda-se ativar a Autenticação Web com password própria **logo após a instalação** — é obrigatória para usar o OTA.

## Limitações conhecidas (risco residual)

| Limitação | Impacto | Mitigação/plano |
|---|---|---|
| **Sem TLS** (HTTP/MQTT em claro) | Credenciais sniffáveis na LAN | Rede local de confiança; TLS no ESP32 tem custo de RAM elevado — avaliado para versão futura |
| **OTA sem assinatura criptográfica** | MD5 garante integridade, não autenticidade (um atacante com acesso à LAN e à password pode flashar firmware próprio) | Ativar auth + password forte; secure boot/assinatura é o próximo passo (requer migração de fluxo de flashing) |
| **Sem encriptação de flash** | Acesso físico lê `config.json` (wifi_pass, MQTT) | Flash encryption em avaliação — muda o fluxo de gravação (esptool encrypt) |
| **Auth desativada por omissão** | Em modo normal, sem password definida, os endpoints ficam acessíveis na LAN | CSRF bloqueado, mas recomenda-se sempre ativar auth; OTA fica bloqueado até ativar |
| **Lockout global (não por IP)** | Um atacante pode bloquear o dono 25s com 3 senhas erradas | Aceitável como tradeoff; por-IP previsto para v2.1 |

## Boas práticas recomendadas ao utilizador

1. Ativar **Autenticação Web** com password ≥ 8 caracteres após a instalação.
2. Manter o dispositivo em **rede local de confiança** (sem exposição direta à internet; DuckDNS expõe apenas o IP do dispositivo — usar com auth ativa).
3. Usar credenciais únicas (não reutilizar passwords de outros serviços).
4. Verificar o MD5 dos binários de release (`checksums.txt`) antes de atualizar.

## Modelo de ameaça

- **Ameaça principal considerada**: atacante na mesma rede local (LAN), incluindo páginas web maliciosas abertas por utilizadores legítimos (CSRF) e vizinhos em alcance WiFi do AP de setup.
- **Fora de âmbito atual**: atacante com acesso físico ao chip (leitura de flash/OTA por porta USB é sempre possível), e ataques à cloud SEMS/GoodWe/etc. (o dispositivo não usa essas clouds para dados, exceto DuckDNS via HTTPS).
