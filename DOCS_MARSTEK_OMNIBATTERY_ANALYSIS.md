# Análise de Integração de Baterias AC — Marstek / Omnibattery

> Documento de referência — análise efetuada a 31/08/2026 com base no estado dos
> repositórios GitHub e do código atual do SolarDiverter.
>
> **Estado**: Fases 1, 2 e 3 **implementadas** (v1.3.6-pro, build 45 — 01/09/2026).
> Fase 4 (Hoymiles MQTT / Sessy) em aberto.

---

## 1. Repositórios GitHub analisados

### 1.1 `ViperRNMC/marstek_venus_modbus` (fonte citada no código do projeto)
- Licença: **MIT** · ~200 estrelas · ativo (release `2026.6.4`, ~2 meses atrás)
- Registo Marstek mais **rigoroso e verificado em hardware real** (E v1/v2, E v3, A, D)
- Documenta registos por modelo (YAMLs `a.yaml`, `d.yaml`, `e_v12.yaml`, `e_v3.yaml`)
  e notas de pesquisa com duplicados/aliases por registo.
- Bridges testadas: Elfin-EW11, PUSR DR134, Waveshare RS485→RJ45, M5Stack RS485.
- **Citado no código SolarDiverter** (`marstek_venus_modbus.h`, linha 35) — a fonte oficial.

### 1.2 `ffunes/Omnibattery` (o "Omnibattery")
- Licença: **GPL-3.0** · 116 estrelas · **muito ativo** (último commit há horas; v1.3.0 há 2 semanas)
- Antigo *Marstek Venus Energy Manager*, renomeado para Omnibattery.
- Baterias suportadas:
  | Marca | Modelos | Protocolo |
  |---|---|---|
  | Marstek | Venus E v1/v2/v3, A, D | Modbus TCP |
  | Zendure | Solarflow 2400 AC+/AC/Pro, 1600 AC+, 800 Pro/Plus/800 | API local (WiFi) |
  | Anker | SOLIX Solarbank Max AC, Solarbank 4 E5000 Pro | Modbus TCP nativo |
  | Sessy | Home Battery | API local (**beta** — procura testers) |
  | Hoymiles | MS-A2, HiBattery | MQTT |
- Testbed real do autor: 1× Venus E v2 + 1× Venus E v3 + 1× Zendure 2400 AC+ (via Elfin-EW11).
- Avisos úteis:
  - Alguns modelos Marstek só aceitam **1 cliente Modbus TCP de cada vez**
    (conflito se SolarDiverter e Home Assistant lerem em simultâneo).
  - Venus E v2/v3: registos de power cap só aceitam **800 W ou 2500 W** no hardware.
  - Família v3 (v3/vA/vD): requer "packet correction" nas respostas Modbus.

### 1.3 Repositórios relacionados
- `Wimpie-ccc/Omnibattery-Peak-Shaving` — fork com peak shaving.
- `AbuAwn/omnibattery-hoymiles-bridge` — bridge MQTT para Hoymiles (útil na fase 4).

---

## 2. Comparação dos registos Marstek (ponto crítico)

### 2.1 SOC (`battery_soc`)

| Modelo | ViperRNMC (verificado) | Omnibattery docs | Omnibattery código | SolarDiverter atual |
|---|---|---|---|---|
| E v1/v2 | **32104 (×1)** | 34002 (÷10) | 32104 (×1) | **34002 (÷10)** |
| E v3 | **34002 (÷10)** | 32104 | 37005 (×1) | **32104 (÷10)** |
| A / D | **34002 (÷10)** | 34002 (÷10) | 34002 (÷10) | — (não suportado) |

### 2.2 Potência da bateria (`battery_power`)

| Modelo | ViperRNMC (verificado) | Omnibattery docs | Omnibattery código | SolarDiverter atual |
|---|---|---|---|---|
| E v1/v2 | **32102 (int32, 2 regs)** | 30001 | 32102 | **30001 (int16)** |
| E v3 | **30001 (int16)** | 32102 | 30001 (int16) | **32102 (int16)** |
| A / D | **30001 (int16)** | 30001 (int16) | 30001 (int16) | — |

### 2.3 Conclusão da comparação

1. **Os presets do SolarDiverter estão trocados face à fonte citada (ViperRNMC):**
   - `marstek_venus_v3` usa 32104/32102 = mapa do **E v1/v2** no ViperRNMC.
   - `marstek_venus_v2` usa 34002/30001 = mapa do **E v3/A/D** no ViperRNMC.
   - Ou seja, o preset "v2" do SolarDiverter é na verdade o correto para uma **Venus E v3**.
   - O Omnibattery tem a mesma ambiguidade nas docs (o mapa provavelmente veio de lá).
2. **Escala do SOC**: o registo 32104 tem escala **×1** nas duas fontes independentes
   (ViperRNMC `e_v12.yaml`: `battery_soc: register 32104, scale: 1`; Omnibattery idem).
   O SolarDiverter aplica **÷10 fixo** nos dois presets → no preset v3 o SOC aparece ≈10×
   mais baixo (ex.: 80% real → 8,0%). O ÷10 só é correto para 34002 (deci-percent).
3. **Largura da potência**: 32102 no E v1/v2 é **int32 (count 2)** no ViperRNMC; o driver
   lê sempre 1 registo int16 → word errada/truncada. 30001 é int16 (ok).
4. **Nota de honestidade**: as duas fontes discordam entre si no mapa v2/v3 e o ViperRNMC
   documenta aliases duplicados (32104 existe no E v3 como "duplicate/alternative" de
   37005). **A validar em hardware real** antes de fixar definitivamente — usar o
   `modbus_read.py` do ViperRNMC para ler os registos de uma unidade real.
5. **O que está correto**: convenção de sinal (+carga / −descarga), porta 502, slave 1,
   FC03, polling 5s com backoff 15s — tudo consistente com as duas fontes.

---

## 3. Problemas detetados na integração atual

| # | Problema | Onde | Gravidade |
|---|---|---|---|
| 1 | Presets v2/v3 trocados face ao ViperRNMC | `source_factory.h` (~l.197–215) | Alta |
| 2 | `soc_div10=true` fixo; 32104 é escala ×1 | `marstek_venus_modbus.h` (l.49–52, 121) | Alta |
| 3 | Potência lida sempre int16 (1 reg); 32102 é int32 | `marstek_venus_modbus.h` (`readHoldingS16`) | Média |
| 4 | UI da bateria AC não envia `soc_scale_10`, `use_32bit_registers`, `swap_words`, `invert_battery_sign` — só envia registos | `script.js` (`buildBatteryAcPayload`, ~l.2763) | Média |
| 5 | Campos já existem em `EnergySourceConfig` mas a factory Marstek ignora-os | `config.h` (l.253–256, 274) vs `source_factory.h` | Média |
| 6 | Sem "packet correction" (família v3) | `marstek_venus_modbus.h` | Baixa (a confirmar) |
| 7 | Sem aviso de "só 1 cliente TCP" (conflito HA + SD) | UI `index.html` (secção bateria AC) | Baixa (documental) |

---

## 4. Outras baterias a ponderar (por ordem de esforço)

### 4.1 Marstek Venus A / D — esforço quase nulo
- Mesmo driver; mapa 34002 (÷10) / 30001 (int16) — **já é o que o preset "v2" faz hoje**.
- Basta adicionar `marstek_venus_a` e `marstek_venus_d` ao dropdown e à factory.
- Atenção: ViperRNMC nota que 34002 é o SOC do *pack 1* (packs extras em 34102…);
  A/D têm MPPT/PV próprios (irrelevante para a leitura AC).

### 4.2 Anker SOLIX Solarbank Max AC / 4 E5000 Pro — **melhor 2º candidato**
- Modbus TCP nativo (porta 502); ativar "Third-Party Control" na app Anker.
- **Só 1 cliente Modbus de cada vez** — mesmo aviso que a Marstek.
- Encaixa diretamente no padrão do `MarstekVenusModbusTCP` (IP + slave + registos).
- Registos SOC/potência documentados no driver `AnkerModbusDriver` do Omnibattery
  (power caps aparecem como sensores ~10036/10038). Extrair lista completa na implementação.

### 4.3 Zendure Solarflow — driver HTTP novo (esforço médio)
- API local WiFi (HTTP/JSON, sem cloud; telemetria push local).
- Modelos: 2400 AC+ / AC / Pro, 1600 AC+, 800 Pro / Plus / 800.
- Implementar como driver HTTP no estilo dos existentes (Fronius/Shelly).
- Muito popular em Portugal — bom argumento de mercado.

### 4.4 Hoymiles MS-A2 / HiBattery — via MQTT (esforço baixo)
- O SolarDiverter já tem `mqtt_source`; seria um preset/config de tópicos.
- Referência: repo `AbuAwn/omnibattery-hoymiles-bridge` (tópicos/valores).

### 4.5 Sessy — adiar
- API local publicada, mas o Omnibattery ainda procura testers (beta) → aguardar maturidade.

### Nota de licença
- ViperRNMC é **MIT** → usar registos/estrutura à vontade com atribuição.
- Omnibattery é **GPL-3.0** → usar apenas como **referência de registos (factos)**;
  **não copiar código** para não contaminar a licença do SolarDiverter.

---

## 5. Recomendação de versionamento

### 5.1 Conclusão: **avançar para a versão seguinte (patch), sem criar nova linha de versão**

- **Atual**: v1.3.4-pro (build 42) — `pro/include/version.h` (PATCH 4).
- **Proposta**: **v1.3.5-pro (build 43)** para as correções Marstek + Venus A/D
  (+ opcionalmente Anker SOLIX).
- **Justificação**:
  1. **Precedente do projeto**: a v1.3.4 adicionou 4 integrações Solplanet + fixes do
     Modbus genérico como *patch* (1.3.3 → 1.3.4). Novas integrações = patch na
     convenção deste projeto.
  2. **Sem breaking changes**: a config é JSON em SPIFFS com defaults por campo
     (`config_manager.h`). As alterações são aditivas (novos campos de escala/largura);
     firmware antigo ignora campos novos e firmware novo usa defaults para campos
     ausentes. **Não é preciso alterar `NVS_SCHEMA_VERSION`** (a config da bateria AC
     não vive no NVS).
  3. **Correções Marstek afetam sobretudo novas seleções**: os utilizadores existentes
     têm os registos gravados na config (o valor gravado sobrepõe o default da factory),
     portanto continuam a funcionar.
- **Quando considerar v1.4.0-pro**: se se quiser marcar o milestone
  "suporte multi-marca de baterias AC" (Marstek + Anker + Zendure) — opcional.
- **Não é necessário 2.x**: nada de quebra de compatibilidade ou mudança de arquitetura.

### 5.2 Cuidado de migração (a registar no CHANGELOG quando se fizer)

- Utilizadores existentes com registos gravados (ex.: v3 → 32104) manterão os valores.
  Quando a escala passar a ser configurável, o comportamento para configs **sem** o
  campo novo deve preservar o atual (÷10 no Marstek) para não surpreender ninguém;
  os novos presets passam a gravar explicitamente a escala correta.
- Como as fontes discordam no mapa v2/v3, documentar que os valores por omissão foram
  alinhados com o ViperRNMC e que a escala é editável para casos atípicos.

### 5.3 O que atualizar no lançamento
1. `pro/include/version.h` → `PATCH 5`, `BUILD_NUMBER 43`, string `"1.3.5-pro"`.
2. `CHANGELOG.md` → nova secção v1.3.5-pro.
3. `releases/` → seguir o padrão `v1.3.5-pro/` + `v1.3.5-pro_build43.zip`.

---

## 6. Plano de implementação proposto (fases)

| Fase | Conteúdo | Versão | Estado |
|---|---|---|---|
| **0** | Validação em hardware real (opcional): ler 32104/32102/34002/30001/37005 com `modbus_read.py` do ViperRNMC numa unidade real | — | recomendada |
| **1** | Corrigir presets Marstek (v3→34002÷10/30001 int16; v1/v2→32104×1/32102 int32), tornar escala/largura/swap configuráveis na UI da bateria AC, adicionar Venus A/D | **v1.3.5-pro** | ✅ feito (build 43) |
| **2** | Anker SOLIX (Modbus TCP nativo, padrão Marstek) | v1.3.5-pro | ✅ feito (build 43) |
| **3** | Zendure Solarflow (driver HTTP local) | **v1.3.6-pro** | ✅ feito (build 44) |
| **4** | Hoymiles via MQTT (preset); Sessy quando estabilizar | futuro | em aberto |

---

## 7. Ficheiros relevantes no projeto

| Ficheiro | Papel |
|---|---|
| `pro/include/models/sources/marstek_venus_modbus.h` | Driver Marstek atual (÷10 fixo, int16 fixo) |
| `pro/include/models/source_factory.h` | Presets `marstek_venus_v2`/`_v3` (~l.197–215) |
| `pro/data_src/script.js` | `onBatteryAcTypeChange`, `buildBatteryAcPayload` (~l.2728–2778) |
| `pro/data_src/index.html` | UI da secção "Bateria AC" (~l.2218–2263) |
| `pro/include/config.h` | `EnergySourceConfig` — campos já existentes (`soc_scale_10`, `use_32bit_registers`, `swap_words`, `invert_battery_sign`) |
| `pro/include/version.h` | Versão atual 1.3.4-pro, build 42 |
| `CHANGELOG.md` | Histórico de versões (precedente v1.3.4 Solplanet) |
