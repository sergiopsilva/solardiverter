# 📘 Manual Completo do SolarDiverter PRO
## Versão 1.3.0-PRO

---

## 📋 Índice

1. [Introdução](#introdução)
2. [Acesso à Interface Web](#acesso-à-interface-web)
3. [Aba Estado](#aba-estado)
4. [Aba Medidores](#aba-medidores)
5. [Aba Potência](#aba-potência)
6. [Aba Temperatura](#aba-temperatura)
7. [Aba MQTT](#aba-mqtt)
8. [Aba Rede](#aba-rede)
9. [Aba Sistema](#aba-sistema)
10. [Aba Logs](#aba-logs)
11. [Aba Sobre](#aba-sobre)
12. [Resolução de Problemas](#resolução-de-problemas)

---

## 🌟 Introdução

O **SolarDiverter PRO** é um controlador inteligente que aproveita o excedente de produção solar, redirecionando-o para aquecer água através de resistências elétricas de forma automática e eficiente.

### Características Principais:
- ✅ **4 Canais PWM Independentes** (versão PRO)
- ✅ **Controlo Automático por Excedente Solar**
- ✅ **Agendamentos Personalizáveis**
- ✅ **Integração MQTT e Home Assistant**
- ✅ **Atualizações OTA (Over-The-Air)**
- ✅ **Interface Web Multi-idioma** (6 idiomas)
- ✅ **Controlo de Temperatura DS18B20**

---

## 🌐 Acesso à Interface Web

### Passo 1: Conectar à Rede WiFi
O SolarDiverter cria uma rede WiFi própria no primeiro arranque:
- **SSID**: `SolarDiverter_XXXXXX`
- **Password**: `12345678`

### Passo 2: Aceder à Interface
1. Conecte-se à rede WiFi do dispositivo
2. Abra o navegador e aceda a: `http://192.168.4.1`
3. Configure a sua rede WiFi na aba **Rede**
4. Após configuração, o dispositivo conecta-se à sua rede local
5. Aceda ao IP atribuído (visível no router ou no ecrã do dispositivo)

### Interface Principal
A interface é composta por 10 abas na barra de navegação:
- **Estado** - Visão geral do sistema
- **Medidores** - Configuração do inversor/medidor
- **Potência** - Controlo de PWM e canais
- **Temperatura** - Sensores e proteções térmicas
- **MQTT** - Configuração MQTT
- **Rede** - Configuração WiFi
- **Sistema** - Definições gerais e OTA
- **Logs** - Registos do sistema
- **Sobre** - Informações e versão
- **Reiniciar** - Reiniciar dispositivo

---

## 📊 Aba Estado

![Estado](../screenshots/01_estado.png)

### Visão Geral
Esta aba mostra o estado atual do sistema em tempo real.

#### Estado do Sistema
Apresenta informações essenciais:
- **Estado WiFi**: 
  - 🟢 **Ligado** - Conectado à rede WiFi (mostra IP)
  - 🔴 **Offline** - Sem conexão
  
- **MQTT**: 
  - 🟢 **Ligado** - Conectado ao broker MQTT
  - 🔴 **Desligado** - Sem conexão MQTT
  
- **Fonte de Dados**: 
  - Mostra o inversor/medidor configurado
  - Exemplo: `Shelly — Shelly EM (Gen1) (192.168.1.18)`
  
- **Tempo Activo**: 
  - Tempo desde o último reinício
  - Formato: `Xh Ym`

#### Modo de Controlo
Selecione o modo de operação com os botões:

1. **🔴 Desligado**
   - PWM totalmente desligado (0%)
   - Não consome energia
   - Use quando não quiser aquecer água

2. **⚡ Automático**
   - **RECOMENDADO para uso normal**
   - Ajusta PWM automaticamente baseado no excedente solar
   - Mantém importação/exportação próxima do setpoint
   - Algoritmo PID inteligente
   
3. **🔧 Manual**
   - Controlo manual do PWM (0-100%)
   - Ignora leituras de excedente
   - Útil para testes ou aquecimento forçado
   
4. **🚀 BOOST**
   - Modo de aquecimento máximo
   - PWM a 100% independente do excedente
   - Pode importar da rede se necessário
   - Use temporariamente para aquecimento rápido

#### Fluxo de Energia
Visualização em tempo real do fluxo energético:

- **☀️ PV (Fotovoltaico)**
  - Produção solar atual em Watts
  - Cor: Amarelo/Dourado
  
- **⚡ Rede**
  - Potência da rede elétrica
  - Positivo: Importação (consumo da rede)
  - Negativo: Exportação (envio para a rede)
  - Cor: Vermelho (importação) / Verde (exportação)
  
- **🏠 Casa**
  - Consumo total da habitação
  - Cor: Azul
  
- **🔁 Inversor**
  - Potência do inversor híbrido (se aplicável)
  - Cor: Roxo
  
- **🔋 Bateria**
  - Estado de carga (SOC %)
  - Potência de carga/descarga
  - Cor: Verde (carga) / Laranja (descarga)
  
- **🤖 Diverter**
  - Potência atual do diverter
  - Percentagem PWM aplicada
  - Cor: Azul escuro

#### 🔌 Canais PWM
A interface mostra até 4 canais independentes (versão PRO):

- **Canal 1** (GPIO 25)
- **Canal 2** (GPIO 26) 🔒 PRO
- **Canal 3** (GPIO 33) 🔒 PRO
- **Canal 4** (GPIO 5) 🔒 PRO

**Cada canal mostra:**
- Nome configurável
- Potência atual (W)
- Duty cycle (%)
- Estado (Ligado/Desligado)

> **ℹ️ Nota PRO**: Os canais 2, 3 e 4 ficam bloqueados até ativar a licença PRO. Aparecem visíveis mas não configuráveis.

#### Energia & Boost
- **Energia Hoje**: Total desviado hoje (kWh)
- **Período Tarifário**: Horário atual (Vazio/Ponta/Cheias)
- **Tarifa Aquecendo**: Indica se o agendamento tarifário está ativo
- **Estado Boost**: Mostra se o modo Boost está ativo

#### Gráficos
Dois gráficos históricos:

1. **Consumo da Resistência (últimas 48h)**
   - Barras horárias de consumo
   - Máximo de 48 horas
   - Atualização automática

2. **Energia Desviada Diária (últimos 30 dias)**
   - Energia total desviada por dia
   - Últimos 30 dias
   - Útil para análise mensal

---

## 📡 Aba Medidores

![Medidores](../screenshots/02_medidores.png)

### Configuração do Leitor de Energia

Esta aba permite configurar o dispositivo que mede a produção solar e consumo da rede.

#### Passo 1: Selecionar Marca
Lista completa de marcas suportadas:
- 🔌 **Shelly** (EM, 3EM, Pro 3EM, Pro EM 50, EM Gen3)
- 🟦 **GoodWe** (todos os modelos)
- 🌱 **Growatt**
- 🦊 **FoxESS**
- ☀️ **Solax**
- 🇦🇹 **Fronius**
- 🇨🇳 **Huawei**
- 🔶 **SolarEdge**
- 🇩🇪 **SMA**
- 🔵 **Victron**
- 🌞 **Sungrow**
- 🔆 **Deye / Sunsynk**
- 💚 **Sofar / ZCS**
- ⚡ **FreeDS**
- 📡 **FreePocket**
- 🌐 **Enphase Envoy**
- ⚙️ **Genérico / Custom**
- 📊 **Energy Meters**
- 🔌 **Porta HAN Contador Inteligente**
- 📡 **MQTT Server**
- 🟩 **Solis (Ginlong)**
- 🛠️ **Simulado** (para testes)
- ⚡ **Sigenergy**
- 🌍 **Solplanet / AISWEI**

#### Passo 2: Selecionar Modelo/Série
Após escolher a marca, selecione o modelo específico.

**Exemplo Shelly:**
- Shelly EM (Gen1)
- Shelly 3EM (Gen1) - Com Fases
- Shelly Pro 3EM (Gen2)
- ⚠️ Shelly Pro EM 50 (Gen2)
- ⚠️ Shelly EM Gen3

**Indicador ✅ Testado**: Modelos com este ícone foram testados e validados.

#### Passo 3: Configurar Conexão

**Para dispositivos HTTP/Modbus:**
- **Endereço IP**: IP local do dispositivo
  - Exemplo: `192.168.1.18`
  - Deve estar na mesma rede que o SolarDiverter
  
**Para MQTT:**
- Configure o tópico MQTT na aba MQTT

#### Informações Importantes
Cada modelo mostra informações específicas de configuração:
- Tipo de conexão (HTTP, Modbus TCP, MQTT)
- Dados lidos (Potência PV, Grid, SOC, etc.)
- Requisitos especiais

#### Guardar Configuração
Clique no botão **"Guardar Configuração"** após preencher os campos.

### ☀️ Leitores PV Adicionais (PRO)

**Funcionalidade PRO exclusiva:**

Configure até 2 dispositivos secundários para leitura de produção fotovoltaica adicional.

**Quando usar:**
- Painéis adicionais não monitorizados pelo inversor principal
- Strings independentes
- Micro-inversores separados

**Como funciona:**
1. Ative "Dispositivo PV Secundário #1" ou "#2"
2. Selecione marca e modelo
3. Configure IP/conexão
4. A soma das leituras PV **substitui** o valor do dispositivo principal

**Exemplo prático:**
- Inversor principal: 5000W
- PV Secundário #1 (microinversor): 800W
- **Total PV considerado**: 5800W

### 🔍 Modbus Scanner (PRO)

**Ferramenta avançada para dispositivos Modbus:**

Permite descobrir e testar registos Modbus sem conhecimento técnico avançado.

**Configurações:**
- **Tipo de Registo**:
  - Holding (FC3) - Leitura/escrita
  - Input (FC4) - Apenas leitura
  
- **Tamanho de Dados**:
  - 16-bit - Valores até 65535
  - 32-bit - Valores maiores

**Como usar:**
1. Configure IP do dispositivo Modbus
2. Selecione tipo de registo
3. Defina endereço inicial e final
4. Clique "Scan"
5. Analise resultados para encontrar registos úteis

---

## ⚡ Aba Potência

![Potência](../screenshots/03_potencia.png)

### Configuração de Canais PWM

Esta é a aba mais importante para configurar o comportamento do diverter.

#### Modo de Controlo Global
Definido na aba Estado:
- **Desligado**: Todos os canais OFF
- **Automático**: Canais seguem lógica automática
- **Manual**: Controlo manual por canal
- **BOOST**: Máxima potência

#### Configuração Individual por Canal

**Versão PRO: 4 canais independentes**

Cada canal tem as seguintes configurações:

##### 1️⃣ Ativação do Canal
```
☑️ Ativar Canal X
```
- Marque para ativar o canal
- Desmarque para desativar permanentemente

##### 2️⃣ Nome do Canal
```
Nome: [Termoacumulador Principal]
```
- Personalize o nome (max 32 caracteres)
- Aparece nos gráficos e MQTT
- Útil para identificação rápida

##### 3️⃣ GPIO Associado
Cada canal usa um pino específico:
- **Canal 1**: GPIO 25
- **Canal 2**: GPIO 26
- **Canal 3**: GPIO 33
- **Canal 4**: GPIO 5

> ⚠️ **Importante**: Certifique-se de ligar as resistências aos GPIOs corretos!

##### 4️⃣ Modo do Canal
Cada canal pode operar em 3 modos:

**🔴 Desligado**
- Canal permanentemente OFF
- Ignora agendamentos
- 0% PWM

**⚡ Automático**
- Segue lógica de excedente solar
- Ajusta PWM automaticamente
- **Recomendado para uso solar**

**🔧 Manual**
- Define PWM fixo (0-100%)
- Ignora excedente
- Útil para testes ou aquecimento garantido

**🚀 Boost**
- PWM máximo (100%)
- Força aquecimento mesmo importando da rede
- Use temporariamente

##### 5️⃣ PWM Manual (%)
```
Duty Manual: [0-100]%
```
- Só ativo em **Modo Manual**
- Define percentagem fixa de potência
- Exemplos:
  - 25% = 625W (em resistência 2500W)
  - 50% = 1250W
  - 100% = 2500W

##### 6️⃣ Potência Máxima (W)
```
Potência Máxima: [2500]W
```
- Potência nominal da resistência ligada ao canal
- Usado para cálculos de energia
- Importante para estimativas corretas

**Exemplos comuns:**
- Resistência 2.5kW: `2500`
- Resistência 3kW: `3000`
- Resistência 1.5kW: `1500`

##### 7️⃣ Sensor de Temperatura
```
Sensor de Temperatura: [-- Selecione --]
```
- Associe um sensor DS18B20 ao canal
- Permite controlo por temperatura
- Configure limites na aba Temperatura

##### 8️⃣ Agendamentos
Cada canal suporta até **4 agendamentos independentes**:

**Agendamento #1, #2, #3, #4**

```
☑️ Ativar Agendamento
Início: [22:00]
Fim: [07:00]
Dias: ☑️Seg ☑️Ter ☑️Qua ☑️Qui ☑️Sex ☐Sáb ☐Dom
Modo: [Boost ▼]
```

**Campos:**
- **Ativar**: Marque para ativar o agendamento
- **Hora Início**: HH:MM (formato 24h)
- **Hora Fim**: HH:MM (formato 24h)
- **Dias da Semana**: Selecione dias ativos
- **Modo Agendamento**:
  - **Auto**: Segue excedente solar
  - **Manual**: Usa PWM fixo definido
  - **Boost**: PWM 100% (aquecimento forçado)
  - **Off**: Desliga canal

**Exemplos práticos:**

**Exemplo 1: Tarifa Bi-horária**
```
Agendamento #1: Vazio Noturno
- Início: 22:00
- Fim: 08:00
- Dias: Todos
- Modo: Boost (aproveitar tarifa baixa)
```

**Exemplo 2: Complemento Solar**
```
Agendamento #1: Manhã
- Início: 10:00
- Fim: 17:00
- Dias: Segunda a Sexta
- Modo: Auto (aproveitar sol)
```

**Exemplo 3: Dia/Noite Combinado**
```
Agendamento #1: Dia Solar
- Início: 09:00
- Fim: 18:00
- Modo: Auto

Agendamento #2: Noite Tarifa
- Início: 22:00
- Fim: 07:00
- Modo: Boost
```

##### 9️⃣ Desfasamento PWM
```
Desfasamento: [0-255]
```
- **Só relevante com múltiplos canais**
- Evita picos de corrente simultâneos
- Distribui consumo ao longo do ciclo PWM

**Valores recomendados:**
- Canal 1: `0` (referência)
- Canal 2: `64` (90° desfasado)
- Canal 3: `128` (180° desfasado)
- Canal 4: `192` (270° desfasado)

**Porquê desfasar?**
- Reduz stress na rede elétrica
- Minimiza harmónicos
- Distribui picos de arranque

#### Parâmetros Globais de Controlo

##### Setpoint de Importação
```
Setpoint de Importação: [50]W
```
- Potência desejada de importação/exportação da rede
- **Valores positivos**: Permite importar até X watts
- **Valores negativos**: Tenta exportar -X watts
- **Zero**: Tenta balanço perfeito (nem importa nem exporta)

**Exemplos:**
- `50W`: Permite importar até 50W (recomendado)
- `0W`: Balanço perfeito
- `-100W`: Tenta exportar 100W

##### Limiar de Excesso
```
Limiar de Excesso: [50]W
```
- Excedente mínimo para ligar PWM
- Evita oscilações com valores baixos
- **Recomendado**: 50-100W

**Como funciona:**
- Se excedente < limiar: PWM desliga
- Se excedente > limiar: PWM ativa

##### Ganhos PID

**Controlo avançado do algoritmo automático:**

```
Ganho Proporcional (Kp): [0.15]
Ganho Integral (Ki): [0.0005]
Ganho Derivativo (Kd): [0.0]
```

**⚠️ Apenas para utilizadores avançados!**

**O que são:**
- **Kp**: Resposta à diferença atual (erro)
- **Ki**: Correção de erros acumulados
- **Kd**: Antecipação de mudanças

**Valores padrão funcionam bem para 95% dos casos.**

**Quando ajustar:**
- Sistema muito lento: Aumentar Kp
- Oscilações constantes: Diminuir Kp, aumentar Ki
- Sobrecompensação: Ajustar Kd

##### Deadband
```
Deadband: [20]W
```
- Zona morta para evitar ajustes mínimos
- Se erro < deadband: Não ajusta
- Reduz oscilações

##### Limites de Ajuste
```
Ajuste Mínimo: [1]%
Ajuste Máximo: [5]%
```
- **Ajuste Mínimo**: Variação mínima de PWM por ciclo
- **Ajuste Máximo**: Variação máxima de PWM por ciclo

**Impacto:**
- Valores baixos: Ajustes suaves, resposta lenta
- Valores altos: Ajustes rápidos, pode oscilar

##### Frequência PWM
```
Frequência PWM: [1]Hz
```
- Frequência da onda PWM
- **Recomendado**: 1-5Hz para resistências
- Valores muito altos podem causar interferências

##### Máx. Importação
```
Máxima Importação Permitida: [3000]W
```
- Limite de importação em modo BOOST
- Protege contra consumos excessivos da rede
- Se importação > limite: Reduz PWM

**Exemplo:**
- Limite: `2000W`
- Se tentar importar 2500W, PWM reduz automaticamente

#### Estatísticas de Energia

**Mostra dados acumulados:**
- **Energia Desviada Hoje**: kWh desviados hoje
- **Energia Desviada Mês**: kWh do mês atual
- **Energia Desviada Total**: kWh desde instalação

**Botão Reset:**
```
🔄 Reset Estatísticas
```
- Reinicia contadores
- Não afeta histórico de gráficos

#### Guardar Configurações
Clique em **"💾 Guardar Definições de Potência"** após qualquer alteração.

---

## 🌡️ Aba Temperatura

![Temperatura](../screenshots/04_temperatura.png)

### Sensores de Temperatura DS18B20

#### Procurar Sensores
Botão: **"Procurar Sensores"**

1. Clique para iniciar scan do barramento OneWire
2. Todos os sensores DS18B20 conectados são detectados
3. Cada sensor mostra:
   - Endereço único (ID)
   - Temperatura atual
   - Estado (OK/Erro)

#### Atribuição de Sensores

**Sensor Água/Termoacumulador**
- **Principal sensor do sistema**
- Mede temperatura da água no depósito
- Usado para bandas de temperatura
- Essencial para segurança térmica

**Sensor TRIAC**
- Mede temperatura do dissipador/TRIAC
- Proteção contra sobreaquecimento
- Desliga se ultrapassar limite

**Sensor Ambiente**
- Temperatura ambiente (opcional)
- Apenas informativo
- Pode ser usado em automações MQTT

**Sensores Extra 1, 2, 3, 4, 5**
- Até 5 sensores adicionais
- Nome personalizável
- Útil para monitorizar múltiplos pontos
- Exemplos:
  - Retorno solar térmico
  - Temperatura piscina
  - Temperatura garagem

#### Controlo por Banda de Temperatura

##### Banda em Modo AUTO

```
☑️ Activar banda de temperatura (AUTO)
Temp. Mín. (°C): [40]
Temp. Máx. (°C): [65]
```

**Como funciona:**
- **Abaixo do mínimo**: Força PWM LIGADO
- **Entre mín-máx**: Controlo normal
- **Acima do máximo**: Força PWM DESLIGADO

**Exemplo prático:**
- Água a 35°C: PWM força ligado (aquece mesmo sem sol)
- Água a 50°C: PWM automático normal
- Água a 68°C: PWM desliga (proteção)

**Quando usar:**
- Garantir temperatura mínima de conforto
- Proteção contra sobreaquecimento
- Complemento solar + elétrico

##### Banda em Modo MANUAL

```
☑️ Activar banda de temperatura (MANUAL)
Temp. Mín. (°C): [40]
Temp. Máx. (°C): [65]
```

**Diferença do AUTO:**
- **Abaixo do mínimo**: PWM 100%
- **Acima do máximo**: PWM 0%

**Quando usar:**
- Modo manual com proteção térmica
- Aquecimento controlado por temperatura

#### Temperatura Mínima de Segurança

```
☑️ Activar segurança de temperatura mínima
Temperatura mínima (°C): [45]
Histerese (°C): [3]
PWM (%): [100]
```

**Proteção contra arrefecimento:**

Se temperatura < mínimo:
1. Liga PWM ao valor definido (ex: 100%)
2. Mantém até temperatura > (mínimo + histerese)
3. Garante água quente sempre disponível

**Exemplo:**
- Mínimo: 45°C
- Histerese: 3°C
- Água a 44°C → Liga PWM 100%
- Aquece até 48°C (45+3)
- Desliga e volta ao controlo normal

**Útil para:**
- Garantir água quente de manhã
- Evitar duchas frias
- Complemento em dias sem sol

#### Protecção Térmica

```
Temp. Máx. Triac (°C): [65]
```

**Proteção de hardware:**
- Monitora sensor TRIAC
- Se temperatura > limite: DESLIGA tudo
- Espera arrefecer 5°C antes de religar
- **IMPORTANTE**: Evita danos no hardware!

**Recomendações:**
- TRIAC com dissipador: 65-75°C
- TRIAC sem dissipador: 55-65°C
- Com ventilação forçada: 75-85°C

#### Detecção de Termostato Saturado

```
☑️ Activar detecção de termostato saturado
PWM mínimo para activar (%): [50]
Limiar de exportação (W): [200]
SOC máximo bateria (%): [98]
```

**ℹ️ Apenas para gráficos - não controla PWM**

**Problema que resolve:**
Quando o termoacumulador está cheio:
- Termostato desliga resistência
- PWM está ligado mas não consome energia
- Leituras mostram excedente que não existe
- Gráficos ficam inflacionados

**Solução:**
Se detectar:
- PWM > mínimo (ex: 50%)
- Exportação > limiar (ex: 200W)
- SOC bateria > máximo (ex: 98%)

Então:
- Suspende registo de potência nos gráficos
- Evita dados errados no histórico

**Quando ativar:**
- Se usar cálculos aproximados de energia
- Se notar dados irreais nos gráficos
- **Não necessário se tiver medição real da resistência**

#### Guardar Definições
Botão: **"💾 Guardar Definições de Temperatura"**

---

## 📡 Aba MQTT

![MQTT](../screenshots/05_mqtt.png)

### Configuração MQTT

Permite integração com Home Assistant, Node-RED, e outros sistemas.

#### Configuração Básica

```
IP do Broker: [192.168.1.238]
Porta: [1883]
Utilizador: [mqtt]
Palavra-passe: [********]
☑️ Ativar MQTT
```

**Campos:**
- **IP do Broker**: Endereço do servidor MQTT
  - Mosquitto, Home Assistant MQTT broker, etc.
  - Deve estar na mesma rede

- **Porta**: Geralmente `1883` (não encriptado)
  - Porta `8883` para MQTT SSL (não suportado atualmente)

- **Utilizador/Senha**: Credenciais MQTT
  - Deixe vazio se o broker não exigir autenticação

- **Ativar MQTT**: Marque para ativar comunicação

#### Tópicos MQTT Automáticos

**Base:** `solardiverter/<device_id>/`

**Publicados pelo SolarDiverter:**
```
solardiverter/c44558b7b3f8/status          # JSON com estado completo
solardiverter/c44558b7b3f8/energy          # Dados de energia
solardiverter/c44558b7b3f8/power           # Potências em tempo real
solardiverter/c44558b7b3f8/temperature     # Temperaturas
solardiverter/c44558b7b3f8/channel1        # Estado canal 1
solardiverter/c44558b7b3f8/channel2        # Estado canal 2
...
```

**Subscritos (comandos):**
```
solardiverter/c44558b7b3f8/cmd/mode        # Mudar modo: off/auto/manual/boost
solardiverter/c44558b7b3f8/cmd/duty        # Definir PWM manual
solardiverter/c44558b7b3f8/cmd/channel1    # Comandos canal específico
```

#### Home Assistant Auto-Discovery

**Automático!** O SolarDiverter publica configurações de descoberta:

```
homeassistant/sensor/solardiverter_c44558b7b3f8/config
homeassistant/switch/solardiverter_c44558b7b3f8_ch1/config
...
```

**Entidades criadas automaticamente:**
- Sensores de potência (PV, Grid, Diverter)
- Sensores de temperatura
- Interruptores de canais
- Sensores de energia
- Controlo de modo

**Após ativar MQTT:**
1. Aceda ao Home Assistant
2. Vá a **Configuração → Dispositivos**
3. Procure **"SolarDiverter"**
4. Todas as entidades aparecem automaticamente!

#### Exemplo Node-RED

**Subscrever estado:**
```javascript
// Tópico: solardiverter/+/status
{
  "wifi_connected": true,
  "mqtt_connected": true,
  "pv_power": 4500,
  "grid_power": -200,
  "diverter_power": 1250,
  "duty_cycle": 50,
  "mode": "auto",
  "temp_water": 55.2
}
```

**Enviar comando:**
```javascript
// Tópico: solardiverter/c44558b7b3f8/cmd/mode
// Payload: "boost"
```

#### Botão Guardar
**"Guardar MQTT"** - Aplica configurações e reconecta ao broker.

---

## 🌐 Aba Rede

![Rede](../screenshots/06_rede.png)

### Configuração WiFi

#### Redes Disponíveis

**Scan Automático:**
- Clique no dropdown "Redes Disponíveis"
- Sistema faz scan de redes WiFi
- Mostra lista com sinal (RSSI)

**Seleção Manual:**
```
SSID: [asus_2]
Palavra-passe: [********]
```

**Dicas:**
- Use redes 2.4GHz (ESP32 não suporta 5GHz)
- Evite redes com caracteres especiais no SSID
- Senha até 63 caracteres

#### Rede de Backup (Opcional)

**Redundância WiFi:**
```
SSID de Backup: [vodafone_backup]
Palavra-passe de Backup: [********]
```

**Como funciona:**
1. Tenta conectar à rede principal
2. Se falhar após 30s, tenta rede backup
3. Alterna entre redes se uma cair

**Quando usar:**
- Duas redes WiFi diferentes
- Redundância em instalações críticas
- Hotspot móvel como backup

#### Definições IP

**DHCP (Recomendado):**
```
☑️ Usar DHCP
```
- IP automático atribuído pelo router
- **Mais fácil e recomendado**

**IP Estático (Avançado):**
```
☐ Usar DHCP
IP Estático: [192.168.1.100]
Gateway: [192.168.1.1]
Máscara: [255.255.255.0]
DNS Primário: [8.8.8.8]
DNS Secundário: [8.8.4.4]
```

**Quando usar IP estático:**
- Acesso remoto via port forwarding
- Integração com sistemas que exigem IP fixo
- Rede sem servidor DHCP

#### Guardar e Reiniciar
Botão: **"💾 Guardar Definições de Rede e Reiniciar"**

**⚠️ Atenção:**
- Dispositivo reinicia após salvar
- Perde conexão temporariamente
- Reconecta à nova rede WiFi
- Encontre novo IP no router se mudou de rede

---

## ⚙️ Aba Sistema

![Sistema - Parte 1](../screenshots/07_sistema_1.png)
![Sistema - OTA](../screenshots/07_sistema_ota.png)

### 🌐 Data e Hora

#### Idioma da Interface
```
🇵🇹 Português
🇬🇧 English
🇩🇪 Deutsch
🇪🇸 Español
🇫🇷 Français
🇮🇹 Italiano
```
- Tradução completa da interface
- Aplica imediatamente

#### Servidor NTP
```
Servidor NTP: [pool.ntp.org]
```
- Sincronização automática de hora
- Alternativas: `time.google.com`, `time.cloudflare.com`

#### Fuso Horário
```
Selecção de Fuso Horário:
  Região: [Europe]
  Cidade: [Lisbon]

☑️ Ativar Horário de Verão

String TZ (Posix): [WET0WEST,M3.5.0/1,M10.5.0]
```

**Exemplos de Strings TZ:**
- **Portugal**: `WET0WEST,M3.5.0/1,M10.5.0`
- **Espanha**: `CET-1CEST,M3.5.0,M10.5.0/3`
- **Brasil (Brasília)**: `<-03>3`
- **Reino Unido**: `GMT0BST,M3.5.0/1,M10.5.0`

### 🔒 Autenticação

```
☑️ Activar Autenticação Web
Utilizador: [admin]
Palavra-passe: [********]
```

**Proteção da interface:**
- Exige login para aceder à interface
- Protege contra acessos não autorizados
- **Recomendado se expor à internet**

### Definições do Ecrã

```
Tempo Limite do Ecrã (segundos): [180]
0 = Sempre Ligado
```
- Se tiver ecrã LCD/OLED conectado
- Desliga ecrã após X segundos de inatividade
- Economiza energia

### 🔑 Ativação PRO

![Ativação PRO](../screenshots/07_sistema_ativacao.png)

#### Estado da Licença

**Antes da ativação:**
```
🔒 VERSÃO LITE
Chip ID: c44558b7b3f8
📧 Envie o Chip ID para alternativa.iot@gmail.com
```

**Após ativação:**
```
✅ PRO ATIVADO
Chip ID: c44558b7b3f8
Todas as funcionalidades desbloqueadas
```

#### Como Ativar

1. **Copiar Chip ID:**
   - Clique em **"📋 Copiar"**
   - Chip ID copiado: `c44558b7b3f8`

2. **Solicitar Chave:**
   - Envie email para: `alternativa.iot@gmail.com`
   - Assunto: "Ativação SolarDiverter PRO"
   - Corpo: "Chip ID: c44558b7b3f8"

3. **Receber Chave:**
   - Receberá chave de ativação por email
   - Exemplo: `cTMvsuge21/cTKLRp+9xPzzW...`

4. **Aplicar Chave:**
   - Cole chave no campo
   - Clique **"Ativar PRO"**
   - Dispositivo valida e ativa

5. **Confirmação:**
   - Mensagem: ✅ **"PRO ativado com sucesso!"**
   - Canais 2, 3, 4 desbloqueados
   - Funcionalidades PRO ativas

#### Funcionalidades Desbloqueadas

✅ **4 Canais PWM** (em vez de 1)  
✅ **Agendamentos Múltiplos** (4 por canal)  
✅ **Leitores PV Adicionais** (até 2)  
✅ **Modbus Scanner**  
✅ **Controlo Individual** por canal  
✅ **Modo Boost** por canal  
✅ **Desfasamento PWM**  

### 💾 Backup e Restauro

#### Exportar Configuração
Botão: **"⬇️ Exportar Configuração"**

- Download de ficheiro `config.json`
- Contém TODAS as configurações:
  - WiFi (senha incluída)
  - MQTT
  - Canais PWM
  - Agendamentos
  - Temperaturas
  - Etc.

**Quando exportar:**
- Antes de atualizar firmware
- Backup regular (mensal)
- Antes de alterações grandes

#### Importar Configuração
Botão: **"⬆️ Importar Configuração"**

- Carrega ficheiro `config.json`
- Restaura todas as configurações
- **Sobrescreve configuração atual!**

**Quando importar:**
- Após atualização de firmware
- Restaurar configuração anterior
- Clonar configuração para outro dispositivo

### 🚀 Atualizações OTA

![OTA](../screenshots/07_sistema_ota.png)

**Over-The-Air Updates - Atualizações remotas via WiFi**

#### 📋 Ordem de Atualização

**⚠️ IMPORTANTE - Siga esta ordem:**

```
1️⃣ Primeiro: Atualize o Firmware (.bin do firmware)
2️⃣ Depois: Atualize a Interface Web (.bin do SPIFFS)
```

**Porquê esta ordem?**
- Firmware pode ter mudanças na estrutura SPIFFS
- SPIFFS novo pode não funcionar com firmware antigo
- Evita incompatibilidades

#### 💾 Atualizar Firmware

```
📁 Escolher firmware.bin
⬆️ Enviar Firmware
```

**Passos:**
1. Download `firmware_pro.bin` da release
2. Clique **"📁 Escolher firmware.bin"**
3. Selecione ficheiro
4. Clique **"⬆️ Enviar Firmware"**
5. Aguarde barra de progresso (30-60 seg)
6. Dispositivo reinicia automaticamente
7. Espere ~30 segundos
8. Aceda novamente à interface

**Tamanho típico:** 1.2-1.5 MB

#### 🌐 Atualizar Interface Web (SPIFFS)

```
📁 Escolher spiffs.bin
⬆️ Enviar SPIFFS
```

**Passos:**
1. Download `spiffs.bin` da release
2. Clique **"📁 Escolher spiffs.bin"**
3. Selecione ficheiro
4. Clique **"⬆️ Enviar SPIFFS"**
5. Aguarde barra de progresso (40-90 seg)
6. Dispositivo reinicia
7. **Force refresh no browser** (Ctrl+F5)
8. Interface atualizada!

**Tamanho típico:** 896 KB (SPIFFS completo)

#### ℹ️ Informações Importantes

**✅ Antes de atualizar:**
- Certifique-se de estar na mesma rede WiFi
- Exporte configuração (backup)
- Feche outras abas do SolarDiverter

**⚠️ Durante atualização:**
- **NÃO desligue o dispositivo!**
- **NÃO feche o browser!**
- Aguarde conclusão completa
- Tempo típico: 30-60 segundos

**✅ Após atualização:**
- Dispositivo reinicia automaticamente
- Aguarde ~30 segundos
- Recarregue página (F5 ou Ctrl+F5)
- Verifique versão na aba "Sobre"

**🔧 Em caso de erro:**
- Pode repetir upload
- Se falhar múltiplas vezes:
  - Use cabo USB
  - Flash via USB com `esptool`
  - Veja pasta `releases/v1.3.0-pro-ota/`

#### Histórico de Atualizações
**Verifique CHANGELOG.md para novidades em cada versão!**

### Zona de Perigo

**⚠️ Ações irreversíveis!**

#### Reiniciar Dispositivo
Botão: **"Reiniciar Dispositivo"**
- Reinicia ESP32
- Não perde configurações
- Útil se travar

#### Repor Definições de Fábrica
Botão: **"Repor Definições de Fábrica"**

**⚠️ ATENÇÃO:**
- **Apaga TODAS as configurações!**
- Volta ao estado inicial
- Perde WiFi, MQTT, agendamentos, tudo!
- **Exporte configuração antes!**

**Quando usar:**
- Problemas graves de configuração
- Venda/transferência do dispositivo
- Recomeçar do zero

### Guardar Todas as Definições
Botão: **"Guardar Todas as Definições"**
- Salva alterações de data/hora, idioma, etc.
- Não reinicia dispositivo

---

## 📜 Aba Logs

![Logs](../screenshots/08_logs.png)

### Registos do Sistema

**Console em tempo real do SolarDiverter**

#### Tipos de Mensagens

**Formato:**
```
[timestamp][nível][módulo] mensagem
```

**Níveis:**
- **[I]** - Info: Informação normal
- **[W]** - Warning: Aviso (não crítico)
- **[E]** - Error: Erro (requer atenção)
- **[D]** - Debug: Debug (muito verboso)

**Exemplos:**
```
[1510][W][TEMP] WARNING: No temperature sensors found on OneWire bus!
[16:23:58][E][WIFI] Async WiFi scan failed with error: -2
[12:34:56][I][MQTT] Connected to MQTT broker
[09:15:22][I][PWM] Channel 1: Duty set to 45% (115/255)
```

#### Módulos Comuns

- **[WIFI]** - Conexão WiFi
- **[MQTT]** - Comunicação MQTT
- **[HTTP]** - Servidor web
- **[PWM]** - Controlo PWM
- **[TEMP]** - Sensores temperatura
- **[ENERGY]** - Leituras energia
- **[SCHEDULE]** - Agendamentos
- **[PID]** - Controlo PID
- **[NVS]** - Armazenamento configuração

#### Atualização Automática
- Logs atualizam automaticamente a cada 5 segundos
- Últimas 50 linhas visíveis

#### Botão Atualizar
**"Atualizar Registos"** - Força atualização imediata

#### Interpretar Logs

**Mensagens Comuns OK:**
```
[I][WIFI] Connected to asus_2, IP: 192.168.1.86
[I][MQTT] Connected to broker at 192.168.1.238
[I][ENERGY] PV: 4500W, Grid: -200W, Diverter: 1250W
[I][PWM] Auto mode: Adjusting duty to 52%
```

**Avisos Normais:**
```
[W][TEMP] No temperature sensors found
→ Normal se não tiver sensores DS18B20

[W][MQTT] Disconnected from broker
→ Pode ser falha temporária, reconecta automaticamente
```

**Erros que Exigem Atenção:**
```
[E][WIFI] Connection failed after 30s
→ Verifique senha WiFi, sinal fraco

[E][HTTP] Failed to fetch data from inverter
→ Verifique IP do inversor, conexão rede

[E][TEMP] Sensor error: CRC mismatch
→ Cabo do sensor com mau contacto
```

#### Dicas de Troubleshooting

**WiFi desconecta frequentemente:**
```
[E][WIFI] Disconnected: reason 201
```
- Sinal fraco: Aproxime router ou use extensor
- Interferências: Mude canal WiFi
- Sobrecarga: Reduza dispositivos na rede

**MQTT não conecta:**
```
[E][MQTT] Connection refused
```
- Verifique IP e porta do broker
- Confirme utilizador/senha
- Broker está ativo?

**Leituras de energia erradas:**
```
[E][HTTP] Timeout reading from 192.168.1.18
```
- Inversor offline ou IP errado
- Firewall bloqueando acesso
- Configuração de marca/modelo errada

---

## ℹ️ Aba Sobre

![Sobre](../screenshots/09_sobre.png)

### Informação do Projeto

#### ☀️ SolarDiverter
**Controlador inteligente de desvio de energia solar para cargas resistivas**

#### 🧪 Versão Beta
Esta é uma versão de testes (BETA):
- Podem existir bugs
- Comportamentos inesperados
- Funcionalidades incompletas
- **Recomenda-se monitorização regular**

#### 📖 O que é?

O SolarDiverter aproveita o excedente de produção solar, redirecionando-o para aquecer água através de resistências de forma inteligente e automática.

**Funcionamento:**
- Controlo PWM 0-100% em tempo real
- Ajusta automaticamente baseado no excedente
- Mantém balanço próximo do setpoint
- Maximiza autoconsumo solar

#### ✓ Funcionalidades

- 🌡️ **Controlo de temperatura** com sondas DS18B20
- 📡 **Integração MQTT** e Home Assistant (auto-discovery)
- ⚡ **Limite de potência** máxima de importação
- 📅🕒 **Agendamentos** por horário e dias de semana
- 🔧 **Modos de segurança** para temperatura mínima
- ⚠️ **Proteção de hardware** configurável
- 🔀 **4 canais PWM** independentes e desfasados

#### ✓ Compatível com

**Inversores:**
Solis, Solax, GoodWe, FoxESS, Growatt, Fronius, Huawei, SolarEdge, SMA, Sigenergy

**Medidores:**
Shelly EM/3EM/Pro, SDM120/630, Fronius Smart Meter, MQTT

**Contadores E-Redes:**
Onofre HAN, EasyHAN

**Integrações:**
Home Assistant (MQTT Discovery), Node-RED, API REST

#### ℹ️ Informação

| Campo | Valor |
|-------|-------|
| **Versão** | V1.3.0-pro |
| **Build** | May 2 2026 10:13:51 |
| **Autor** | Sérgio da Silva |
| **Projeto** | AlternativaIOT |
| **Licença** | Uso pessoal, não comercial |
| **Device ID** | c44558b7b3f8 |

#### 💙 Apoiar o Projeto

Se este projeto foi útil, considera apoiar o desenvolvimento:

**☕ PayPal:** [paypal.me/sergiopdasilva](https://paypal.me/sergiopdasilva)

O teu apoio ajuda a:
- Manter o projeto ativo
- Adicionar novas funcionalidades
- Suportar mais dispositivos
- Melhorar documentação

**Obrigado pelo teu apoio! 🙏**

#### ⚠️ Termos de Utilização

Este projeto é disponibilizado **exclusivamente para uso pessoal e privado**.

**Proibido:**
- ❌ Utilização comercial
- ❌ Reprodução para venda
- ❌ Redistribuição comercial
- ❌ Modificação para produtos comerciais
- ❌ Integração em serviços pagos
- ❌ Qualquer forma de exploração económica

**Permitido:**
- ✅ Uso pessoal/privado
- ✅ Modificações pessoais
- ✅ Partilha de experiências (não comercial)

**Autorização comercial:**
Contacte o autor para autorização prévia por escrito.

#### Copyright
```
© 2026 AlternativaIOT - Sérgio da Silva
Todos os direitos reservados
```

---

## 🔧 Resolução de Problemas

### Problemas WiFi

#### Não conecta à rede WiFi
**Sintomas:** LED WiFi piscando constantemente

**Soluções:**
1. Verifique senha WiFi (sensível a maiúsculas)
2. Certifique-se que usa rede 2.4GHz (não 5GHz)
3. Aproxime dispositivo do router
4. Evite caracteres especiais no SSID/senha
5. Tente modo AP: Reset e configure novamente

#### WiFi desconecta frequentemente
**Sintomas:** Perde conexão regularmente

**Soluções:**
1. Melhore sinal WiFi (extensor, aproximar router)
2. Configure rede backup
3. Atualize firmware do router
4. Mude canal WiFi no router (menos congestionado)
5. Reduza número de dispositivos na rede

#### Não encontra IP do dispositivo
**Sintomas:** Não sabe qual IP atribuído

**Soluções:**
1. Verifique router/app do router (lista de clientes DHCP)
2. Use app "Fing" ou "Network Scanner" no telemóvel
3. Procure dispositivo com hostname "solardiverter"
4. Configure IP estático na aba Rede

### Problemas MQTT

#### MQTT não conecta
**Sintomas:** Mostra "Desligado" na aba Estado

**Soluções:**
1. Verifique IP do broker (ping 192.168.1.X)
2. Confirme porta (geralmente 1883)
3. Teste utilizador/senha
4. Verifique se broker está ativo
5. Logs devem mostrar erro específico

#### Home Assistant não descobre dispositivo
**Sintomas:** Entidades não aparecem no HA

**Soluções:**
1. Verifique se MQTT está ligado (aba Estado)
2. Confirme que HA tem integração MQTT ativa
3. Reinicie SolarDiverter (publica discovery novamente)
4. Verifique tópicos no MQTT Explorer:
   ```
   homeassistant/sensor/solardiverter_...
   ```
5. Force atualização: **Configuração → Dispositivos → Atualizar**

### Problemas Leitura de Energia

#### Não lê dados do inversor
**Sintomas:** PV/Grid mostram "0 W" ou "--"

**Soluções:**
1. **Ping ao IP do inversor** - Está acessível?
2. Confirme marca e modelo corretos
3. Verifique firewall do inversor
4. Teste URL diretamente no browser:
   ```
   http://192.168.1.X/status  (Shelly)
   http://192.168.1.X/api     (GoodWe)
   ```
5. Logs mostram erros específicos
6. Alguns inversores exigem ativar API local

#### Leituras erradas/inconsistentes
**Sintomas:** Valores não batem certo

**Soluções:**
1. Verifique se modelo está correto
2. Inversor pode ter atualização firmware
3. Compare com app do fabricante
4. Logs mostram valores lidos vs processados
5. Contacte suporte se persistir

### Problemas PWM

#### PWM não liga
**Sintomas:** Duty 0% mesmo com excedente

**Soluções:**
1. Verifique **Modo de Controlo** (deve ser Auto)
2. Confirme canal está **ativado** (aba Potência)
3. Excedente > **Limiar de Excesso** (ex: 50W)?
4. Temperatura água não está no **máximo da banda**?
5. Protecção térmica TRIAC não ativou?
6. Verifique agendamentos - pode estar forçado OFF

#### PWM não ajusta automaticamente
**Sintomas:** Fica fixo mesmo com variação solar

**Soluções:**
1. Confirme em **Modo Automático** (não Manual)
2. Verifique ganhos PID (usar padrão: Kp=0.15)
3. Deadband muito alta paralisa ajustes
4. Ajuste mín/máx muito baixos = ajustes lentos
5. Logs mostram cálculos PID

#### PWM oscila muito
**Sintomas:** Valor sobe/desce constantemente

**Soluções:**
1. Reduza **Kp** (ex: 0.10 em vez de 0.15)
2. Aumente **Ki** ligeiramente (ex: 0.001)
3. Aumente **Deadband** (ex: 30W em vez de 20W)
4. Aumente **Limiar de Excesso** (ex: 100W)
5. Verifique se medidor tem leituras estáveis

### Problemas Temperatura

#### Sensores não detetados
**Sintomas:** "No temperature sensors found"

**Soluções:**
1. Verifique ligação física:
   - **Data**: GPIO 23 (padrão)
   - **VCC**: 3.3V
   - **GND**: GND
2. **Resistência pullup** 4.7kΩ entre Data e VCC
3. Sensores DS18B20 genuínos (clones dão problemas)
4. Cabo não deve exceder 3-5m
5. Teste sensor com Arduino primeiro

#### Temperatura errada
**Sintomas:** Valor não corresponde à realidade

**Soluções:**
1. Sensor pode estar mal posicionado
2. Água estratificada (quente em cima, frio em baixo)
3. Sensor a ler temperatura exterior do tubo
4. Isole sensor termicamente do ambiente
5. Confirme sensor não está defeituoso

#### Proteção térmica ativa frequentemente
**Sintomas:** PWM desliga com temperatura "normal"

**Soluções:**
1. Aumente limiar de **Temp. Máx. Triac**
2. Melhore dissipação (dissipador maior, ventoinha)
3. Sensor TRIAC mal posicionado (não toca dissipador)
4. TRIAC subdimensionado para potência
5. Verifique se não há curto-circuito

### Problemas OTA

#### Upload OTA falha
**Sintomas:** Erro durante upload

**Soluções:**
1. Certifique-se na **mesma rede WiFi**
2. Feche outras abas do SolarDiverter
3. Use browser moderno (Chrome, Edge)
4. Ficheiro correto (.bin)?
5. Tamanho ficheiro < limite partição (1.5MB firmware)
6. Tente novamente - pode ser timeout temporário

#### Dispositivo não reinicia após OTA
**Sintomas:** Travou após upload

**Soluções:**
1. Aguarde 2-3 minutos (pode estar a processar)
2. Reinicie manualmente (botão reset físico)
3. Se não responder: Flash via USB
4. Use pacote releases/ com esptool

#### Interface desatualizada após OTA
**Sintomas:** Interface antiga mesmo após upload SPIFFS

**Soluções:**
1. **Force refresh**: Ctrl+F5 (Windows) / Cmd+Shift+R (Mac)
2. Limpe cache do browser
3. Abra em janela anónima/privada
4. Tente browser diferente
5. Verifique versão na aba "Sobre"

### Problemas Gerais

#### Interface lenta
**Sintomas:** Demora a carregar/responder

**Soluções:**
1. Sinal WiFi fraco - aproxime ou melhore rede
2. Muitos dispositivos na rede
3. Browser sobrecarregado - feche abas
4. Limpe cache do browser
5. Atualize firmware (melhorias performance)

#### Dispositivo reinicia sozinho
**Sintomas:** Reboots aleatórios

**Soluções:**
1. Fonte alimentação instável/subdimensionada
   - Use fonte **5V 2A mínimo**
   - Cabo USB de qualidade
2. Sobreaquecimento ESP32
3. Curto-circuito em GPIO
4. Firmware corrompido - reflash via USB
5. Logs mostram causa antes de reiniciar

#### Agendamentos não funcionam
**Sintomas:** Não ativa no horário definido

**Soluções:**
1. Verifique **Data/Hora** sincronizada (aba Sistema)
2. Fuso horário correto?
3. Horário de verão ativo se aplicável?
4. Agendamento **ativado** (checkbox marcada)?
5. Dias da semana selecionados?
6. Sobreposição de agendamentos (último prevalece)

#### Configurações não salvam
**Sintomas:** Perde configuração após reiniciar

**Soluções:**
1. Clique **"Guardar"** após alterações!
2. Flash/NVS pode estar corrompida
3. Repor definições de fábrica e reconfigurar
4. Flash via USB pode resolver
5. Exporte configuração como backup

#### LEDs não acendem
**Sintomas:** Sem indicação visual

**Soluções:**
1. LEDs configurados? (opcional)
2. GPIOs corretos?
3. Polaridade correta (ânodo/cátodo)?
4. Resistência limitadora (220Ω-1kΩ)?
5. Firmware pode não ter suporte LED

### Contactar Suporte

**Antes de contactar:**
1. ✅ Exportar configuração (backup)
2. ✅ Anotar versão firmware (aba Sobre)
3. ✅ Copiar logs relevantes (aba Logs)
4. ✅ Descrever problema detalhadamente
5. ✅ Mencionar tentativas de resolução

**Email:** alternativa.iot@gmail.com

**Incluir:**
- Device ID
- Versão firmware
- Descrição problema
- Logs (se aplicável)
- Configuração inversor/medidor

---

## 📝 Notas Finais

### Boas Práticas

✅ **Faça backups regulares** da configuração  
✅ **Monitorize logs** ocasionalmente  
✅ **Atualize firmware** quando disponível  
✅ **Use modo Auto** para melhor eficiência  
✅ **Configure temperatura** para segurança  
✅ **Exporte configuração** antes de mudanças grandes  

### Segurança

⚠️ **Não exponha diretamente à internet** sem VPN  
⚠️ **Use autenticação** se acessível externamente  
⚠️ **Proteja credenciais** WiFi/MQTT  
⚠️ **Verifique proteções térmicas** regularmente  
⚠️ **Não ultrapasse limites** elétricos do hardware  

### Manutenção

🔧 **Mensal:**
- Verifique funcionamento sensores
- Confirme agendamentos ativos
- Análise gráficos de energia

🔧 **Trimestral:**
- Limpeza física do dispositivo
- Verificação dissipadores
- Backup configuração
- Atualização firmware (se disponível)

🔧 **Anual:**
- Revisão completa instalação elétrica
- Verificação apertos terminais
- Teste proteções segurança
- Análise eficiência anual

---

## 📚 Recursos Adicionais

### Documentação Técnica
- **ARCHITECTURE.md** - Arquitetura do sistema
- **BUILD.md** - Compilação firmware
- **TROUBLESHOOTING.md** - Problemas avançados
- **CHANGELOG.md** - Histórico de versões

### Comunidade
- **GitHub Issues** - Reportar bugs
- **Discussions** - Dúvidas e partilha
- **Email** - Suporte direto

### Desenvolvimento
- **Repositório GitHub** - Código fonte
- **API REST** - Documentação endpoints
- **MQTT Topics** - Lista completa tópicos

---

**Versão do Manual:** 1.0  
**Data:** 02/05/2026  
**Autor:** Sérgio da Silva / AlternativaIOT  

---

© 2026 AlternativaIOT - Todos os direitos reservados

