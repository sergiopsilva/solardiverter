# Especificação: Configuração Modbus Universal

## 1. Análise de Viabilidade

### 1.1 Estado Atual do Sistema

| Recurso | Usado | Disponível | % Uso |
|---------|-------|------------|-------|
| Flash (Firmware) | 1.25 MB | 1.31 MB | 95.7% |
| SPIFFS (Data) | ~290 KB | ~1.5 MB | ~19% |
| RAM | 62.8 KB | 327 KB | 19.2% |

### 1.2 Implementação Atual (Limitada)

```cpp
// EnergySourceConfig atual (config.h)
struct EnergySourceConfig {
    char type[32];
    char ip[16];
    uint16_t port;
    uint8_t modbus_id;
    uint16_t grid_reg;      // Apenas 1 registo para grid
    uint16_t pv_reg;        // Apenas 1 registo para PV
    uint16_t soc_reg;       // Apenas 1 registo para SOC
    float scale_factor;     // Escala única para todos
    // ... sem tipo de dados, endianess, etc.
};
```

**Limitações atuais:**
- ❌ Apenas 3 registos configuráveis (grid, pv, soc)
- ❌ Escala única para todos os registos
- ❌ Sem configuração de tipo de dados (assume int32)
- ❌ Sem configuração de endianess (assume ABCD)
- ❌ Sem suporte a registos adicionais (correntes, temperaturas, etc.)

### 1.3 Viabilidade da Nova Estrutura

| Aspecto | Viabilidade | Notas |
|---------|-------------|-------|
| **Memória Flash** | ⚠️ Crítico | Já a 95.7%, novo código aumentará |
| **Memória RAM** | ✅ OK | 19.2% usado, suporta ~20-30 registos dinâmicos |
| **SPIFFS** | ✅ OK | Bastante espaço para config JSON (~10KB estimado) |
| **Complexidade** | ⚠️ Média | Parsing JSON dinâmico, validação de tipos |
| **Compatibilidade** | ✅ OK | Pode coexistir com sistema atual |

### 1.4 Recomendações de Implementação

1. **Limitar registos**: Máximo 16-24 registos configuráveis (para caber em RAM)
2. **Ficheiro separado**: Guardar em `/modbus_config.json` (não no config.json principal)
3. **Lazy loading**: Carregar configuração apenas quando tipo = "modbus_universal"
4. **Fallback**: Manter tipos pré-configurados para marcas populares

---

## 2. Estrutura JSON Proposta

### 2.1 Template Vazio (Universal)

```json
{
  "modbus": {
    "ip": "",
    "porta": 502,
    "slave_id": 1,
    "timeout_ms": 1000,
    "retries": 3,
    "tipo_registo_default": "holding",
    "poll_interval_ms": 2000,
    "use_solarman_v5": false,
    "logger_sn": 0
  },
  "registos": [
    {
      "nome": "",
      "endereco": 0,
      "tipo_registo": "holding",
      "tamanho": "16-bit",
      "tipo_dado": "int16",
      "endianess": "AB",
      "escala": 1.0,
      "offset": 0.0,
      "ativo": true,
      "frequencia_ms": 2000,
      "papel": null
    }
  ],
  "papeis": {
    "grid_power": null,
    "pv_power": null,
    "load_power": null,
    "battery_soc": null,
    "battery_power": null,
    "battery_charge_current": null,
    "battery_discharge_current": null,
    "battery_voltage": null,
    "inverter_state": null,
    "alarm_code": null,
    "temperatura_inversor": null,
    "temperatura_bateria": null,
    "energia_total_kwh": null,
    "energia_dia_kwh": null,
    "frequencia_rede": null,
    "tensao_rede": null,
    "corrente_rede": null,
    "tensao_pv1": null,
    "corrente_pv1": null,
    "potencia_pv1": null,
    "tensao_pv2": null,
    "corrente_pv2": null,
    "potencia_pv2": null,
    "max_charge_power": null,
    "max_discharge_power": null
  }
}
```

### 2.2 Valores Permitidos

#### Transporte Solarman V5 (Deye/Sunsynk, Sofar LSW-3)

Loggers Solarman na porta **8899** NÃO aceitam Modbus TCP puro — usam o protocolo proprietário **V5** (frames `A5 … 15` com SN do logger, sequência, checksum e Modbus RTU+CRC encapsulados). Na config da fonte (firmware 2.0.0-pro build 7+):

- `use_solarman_v5: true` — ativa o encapsulamento V5 (`ModbusTcpGenericSource`).
- `logger_sn` — Nº de série do **LOGGER** (não do inversor), visível na app Solarman ou na página web do logger.
- `modbus_id` = **1** (endereço do inversor no barramento RS-485 do logger).

Perfis com `"transport": "solarman_v5"` em `inverter_profiles.json` mostram automaticamente a secção Solarman na UI.

#### tipo_registo
- `"holding"` - Holding Registers (função 0x03)
- `"input"` - Input Registers (função 0x04)

#### tamanho
- `"16-bit"` - 1 registo (2 bytes)
- `"32-bit"` - 2 registos (4 bytes)
- `"64-bit"` - 4 registos (8 bytes)

#### tipo_dado
- `"int16"` - Inteiro 16-bit com sinal (-32768 a 32767)
- `"uint16"` - Inteiro 16-bit sem sinal (0 a 65535)
- `"int32"` - Inteiro 32-bit com sinal
- `"uint32"` - Inteiro 32-bit sem sinal
- `"float32"` - Ponto flutuante 32-bit (IEEE 754)
- `"int64"` - Inteiro 64-bit com sinal
- `"uint64"` - Inteiro 64-bit sem sinal
- `"float64"` - Ponto flutuante 64-bit (IEEE 754)

#### endianess (ordem dos bytes)
- `"AB"` - Big-endian 16-bit (padrão Modbus)
- `"BA"` - Little-endian 16-bit
- `"ABCD"` - Big-endian 32-bit (padrão)
- `"DCBA"` - Little-endian 32-bit
- `"BADC"` - Mid-big-endian (word swap)
- `"CDAB"` - Mid-little-endian (byte swap)
- `"ABCDEFGH"` - Big-endian 64-bit
- `"HGFEDCBA"` - Little-endian 64-bit

---

## 3. Exemplo Preenchido: Inversor Híbrido Genérico

Este exemplo é compatível com a maioria dos inversores híbridos (Growatt, Deye, GoodWe, Sofar, Sigenergy, Victron, etc.)

```json
{
  "modbus": {
    "ip": "192.168.1.55",
    "porta": 502,
    "slave_id": 1,
    "timeout_ms": 2000,
    "retries": 3,
    "tipo_registo_default": "holding",
    "poll_interval_ms": 2000
  },
  "registos": [
    {
      "nome": "Grid Power",
      "endereco": 30005,
      "tipo_registo": "holding",
      "tamanho": "32-bit",
      "tipo_dado": "int32",
      "endianess": "ABCD",
      "escala": 0.001,
      "offset": 0,
      "ativo": true,
      "frequencia_ms": 1000,
      "papel": "grid_power"
    },
    {
      "nome": "PV Power Total",
      "endereco": 30035,
      "tipo_registo": "holding",
      "tamanho": "32-bit",
      "tipo_dado": "int32",
      "endianess": "ABCD",
      "escala": 0.001,
      "offset": 0,
      "ativo": true,
      "frequencia_ms": 1000,
      "papel": "pv_power"
    },
    {
      "nome": "Battery SOC",
      "endereco": 30014,
      "tipo_registo": "holding",
      "tamanho": "16-bit",
      "tipo_dado": "uint16",
      "endianess": "AB",
      "escala": 0.1,
      "offset": 0,
      "ativo": true,
      "frequencia_ms": 5000,
      "papel": "battery_soc"
    },
    {
      "nome": "Battery Power",
      "endereco": 31012,
      "tipo_registo": "holding",
      "tamanho": "32-bit",
      "tipo_dado": "int32",
      "endianess": "ABCD",
      "escala": 0.001,
      "offset": 0,
      "ativo": true,
      "frequencia_ms": 1000,
      "papel": "battery_power"
    },
    {
      "nome": "Battery Charge Current",
      "endereco": 31014,
      "tipo_registo": "holding",
      "tamanho": "16-bit",
      "tipo_dado": "int16",
      "endianess": "AB",
      "escala": 0.1,
      "offset": 0,
      "ativo": true,
      "frequencia_ms": 2000,
      "papel": "battery_charge_current"
    },
    {
      "nome": "Battery Discharge Current",
      "endereco": 31015,
      "tipo_registo": "holding",
      "tamanho": "16-bit",
      "tipo_dado": "int16",
      "endianess": "AB",
      "escala": 0.1,
      "offset": 0,
      "ativo": true,
      "frequencia_ms": 2000,
      "papel": "battery_discharge_current"
    },
    {
      "nome": "Load Power",
      "endereco": 30020,
      "tipo_registo": "holding",
      "tamanho": "32-bit",
      "tipo_dado": "uint32",
      "endianess": "ABCD",
      "escala": 0.001,
      "offset": 0,
      "ativo": true,
      "frequencia_ms": 2000,
      "papel": "load_power"
    },
    {
      "nome": "Inverter Temperature",
      "endereco": 30025,
      "tipo_registo": "holding",
      "tamanho": "16-bit",
      "tipo_dado": "int16",
      "endianess": "AB",
      "escala": 0.1,
      "offset": 0,
      "ativo": true,
      "frequencia_ms": 10000,
      "papel": "temperatura_inversor"
    },
    {
      "nome": "Daily Energy",
      "endereco": 30100,
      "tipo_registo": "holding",
      "tamanho": "32-bit",
      "tipo_dado": "uint32",
      "endianess": "ABCD",
      "escala": 0.1,
      "offset": 0,
      "ativo": true,
      "frequencia_ms": 60000,
      "papel": "energia_dia_kwh"
    },
    {
      "nome": "Total Energy",
      "endereco": 30102,
      "tipo_registo": "holding",
      "tamanho": "32-bit",
      "tipo_dado": "uint32",
      "endianess": "ABCD",
      "escala": 0.1,
      "offset": 0,
      "ativo": true,
      "frequencia_ms": 60000,
      "papel": "energia_total_kwh"
    },
    {
      "nome": "Max Charge Power",
      "endereco": 30047,
      "tipo_registo": "holding",
      "tamanho": "32-bit",
      "tipo_dado": "uint32",
      "endianess": "ABCD",
      "escala": 0.001,
      "offset": 0,
      "ativo": true,
      "frequencia_ms": 30000,
      "papel": "max_charge_power"
    }
  ],
  "papeis": {
    "grid_power": "Grid Power",
    "pv_power": "PV Power Total",
    "load_power": "Load Power",
    "battery_soc": "Battery SOC",
    "battery_power": "Battery Power",
    "battery_charge_current": "Battery Charge Current",
    "battery_discharge_current": "Battery Discharge Current",
    "battery_voltage": null,
    "inverter_state": null,
    "alarm_code": null,
    "temperatura_inversor": "Inverter Temperature",
    "temperatura_bateria": null,
    "energia_total_kwh": "Total Energy",
    "energia_dia_kwh": "Daily Energy",
    "frequencia_rede": null,
    "tensao_rede": null,
    "corrente_rede": null,
    "tensao_pv1": null,
    "corrente_pv1": null,
    "potencia_pv1": null,
    "tensao_pv2": null,
    "corrente_pv2": null,
    "potencia_pv2": null,
    "max_charge_power": "Max Charge Power",
    "max_discharge_power": null
  }
}
```

---

## 4. Exemplos por Marca (Referência)

### 4.1 Growatt SPH/SPF (Híbrido)

| Registo | Endereço | Tipo | Escala | Papel |
|---------|----------|------|--------|-------|
| Grid Power | 1 (input) | int32 | 0.1 | grid_power |
| PV Power | 5 (input) | uint32 | 0.1 | pv_power |
| Battery SOC | 1014 (holding) | uint16 | 1 | battery_soc |
| Battery Power | 1009 (input) | int32 | 0.1 | battery_power |
| Load Power | 9 (input) | uint32 | 0.1 | load_power |

### 4.2 Deye/Sunsynk (Híbrido)

> **Transporte**: ligação ao **logger Solarman** (porta 8899, protocolo **V5** — `use_solarman_v5: true`, `logger_sn` = SN do logger, `modbus_id` = 1). Mapa validado no SUN-6K-SG05LP1-EU-AM2-P (protocolo 0x0201) contra o doc oficial Deye V1.19 e `VMrenato/homeassistant-deye-tcan485-esphome`.

| Registo | Endereço | Tipo | Escala | Papel |
|---------|----------|------|--------|-------|
| Grid Power | 169 (holding) | int16 | 1 | grid_power |
| PV1 Power | 186 (holding) | uint16 | 1 | pv_power |
| Battery SOC | 184 (holding) | uint16 | 1 | battery_soc |
| Battery Power | 190 (holding) | int16 | 1 | battery_power |
| Load Power | 178 (holding) | uint16 | 1 | load_power |

### 4.3 GoodWe ET/EH (Híbrido)

| Registo | Endereço | Tipo | Escala | Papel |
|---------|----------|------|--------|-------|
| Grid Power | 35140 (holding) | int32 | 1 | grid_power |
| PV Power | 35105 (holding) | uint32 | 1 | pv_power |
| Battery SOC | 37007 (holding) | uint16 | 1 | battery_soc |
| Battery Power | 35183 (holding) | int32 | 1 | battery_power |

### 4.4 Sigenergy

| Registo | Endereço | Tipo | Escala | Papel |
|---------|----------|------|--------|-------|
| Grid Power | 30005 (holding) | int32 | 0.001 | grid_power |
| PV Power | 30035 (holding) | int32 | 0.001 | pv_power |
| Battery SOC | 30014 (holding) | uint16 | 0.1 | battery_soc |
| Battery Power | 30037 (holding) | int32 | 0.001 | battery_power |
| Max Charge | 30047 (holding) | uint32 | 0.001 | max_charge_power |

### 4.5 Victron (via GX)

| Registo | Endereço | Tipo | Escala | Papel |
|---------|----------|------|--------|-------|
| Grid Power | 820 (holding) | int16 | 1 | grid_power |
| PV Power | 850 (holding) | uint16 | 1 | pv_power |
| Battery SOC | 843 (holding) | uint16 | 1 | battery_soc |
| Battery Power | 842 (holding) | int16 | 1 | battery_power |

### 4.6 SDM120/SDM630 (Contadores)

| Registo | Endereço | Tipo | Escala | Papel |
|---------|----------|------|--------|-------|
| Power | 12 (input) | float32 | 1 | grid_power |
| Voltage | 0 (input) | float32 | 1 | tensao_rede |
| Current | 6 (input) | float32 | 1 | corrente_rede |
| Frequency | 70 (input) | float32 | 1 | frequencia_rede |
| Total Energy | 342 (input) | float32 | 1 | energia_total_kwh |

---

## 5. Estrutura C++ Proposta (Referência)

```cpp
// Enums para tipos
enum class ModbusRegType { HOLDING = 0, INPUT = 1 };
enum class ModbusDataType { INT16, UINT16, INT32, UINT32, FLOAT32, INT64, UINT64, FLOAT64 };
enum class ModbusEndian { AB, BA, ABCD, DCBA, BADC, CDAB };

// Estrutura de um registo configurável
struct ModbusRegisterConfig {
    char nome[32];
    uint16_t endereco;
    ModbusRegType tipo_registo;
    uint8_t tamanho_bytes;       // 2, 4, ou 8
    ModbusDataType tipo_dado;
    ModbusEndian endianess;
    float escala;
    float offset;
    bool ativo;
    uint32_t frequencia_ms;
    char papel[32];              // Nome do papel interno ("grid_power", etc.)
};

// Estrutura principal de configuração Modbus Universal
struct ModbusUniversalConfig {
    // Conexão
    char ip[16];
    uint16_t porta;
    uint8_t slave_id;
    uint16_t timeout_ms;
    uint8_t retries;
    ModbusRegType tipo_default;
    uint32_t poll_interval_ms;
    
    // Registos (máximo 24 para caber em RAM)
    static const uint8_t MAX_REGISTOS = 24;
    ModbusRegisterConfig registos[MAX_REGISTOS];
    uint8_t num_registos;
};

// Tamanho estimado em RAM: ~1.5KB para 24 registos
```

---

## 6. Impacto na Interface Web

### Novo tab ou secção necessária:
- Editor de configuração Modbus avançado
- Lista dinâmica de registos (adicionar/remover)
- Dropdowns para tipo de dado, endianess, papel
- Importar/Exportar JSON
- Templates pré-definidos por marca

### Campos da UI por registo:
1. Nome (texto livre)
2. Endereço (número)
3. Tipo de registo (dropdown: holding/input)
4. Tamanho (dropdown: 16/32/64-bit)
5. Tipo de dado (dropdown)
6. Endianess (dropdown)
7. Escala (número decimal)
8. Offset (número decimal)
9. Frequência de leitura (número ms)
10. Papel interno (dropdown com opções + "nenhum")
11. Ativo (checkbox)

---

## 7. Conclusão

### ✅ Viável com limitações:
- Máximo 24 registos configuráveis
- Ficheiro de configuração separado (`/modbus_universal.json`)
- Carregamento lazy (apenas quando necessário)
- Pode coexistir com implementações específicas por marca

### ⚠️ Riscos:
- Aumento do tamanho do firmware (já a 95.7%)
- Complexidade da UI para utilizadores não técnicos
- Necessidade de documentação extensa por marca

### 📋 Próximos passos (se aprovado):
1. Criar estruturas C++ no config.h
2. Implementar ModbusUniversalSource como novo EnergySource
3. Criar parser JSON para carregar/guardar configuração
4. Implementar UI de configuração avançada
5. Criar templates JSON para marcas populares

---

*Documento criado: 27/02/2026*
*Versão: 1.0 - Análise de Viabilidade*
