# Templates de Configuração Modbus Universal

Esta pasta contém templates de configuração JSON para diferentes dispositivos Modbus.

## Ficheiros Disponíveis

| Ficheiro | Descrição |
|----------|-----------|
| `modbus_template_vazio.json` | Template vazio com schema e valores permitidos |
| `modbus_exemplo_hibrido.json` | Exemplo genérico para inversores híbridos |
| `modbus_growatt.json` | Growatt SPH/SPF/MIN/MIC |
| `modbus_deye_sunsynk.json` | Deye e Sunsynk híbridos 1F (SUN-SG01/03/05LP1) |
| `modbus_deye_sg04lp3.json` | Deye/Sunsynk híbridos 3F (SUN-8/12K-SG04LP3) |
| `modbus_sdm_meter.json` | Contadores Eastron SDM120/SDM630 |
| `modbus_victron.json` | Victron via GX (Cerbo/Venus) |

## Como Usar

> ⚠️ **Deye / Sunsynk e Sofar (LSW-3)**: estes loggers Solarman (porta 8899) usam o protocolo proprietário **V5**, não Modbus TCP puro. Nos templates correspondentes preencha `"use_solarman_v5": true` e `"logger_sn"` com o SN do **logger** (não do inversor); `slave_id` fica **1**.

### 1. Copiar Template
Copie o template mais próximo do seu dispositivo.

### 2. Ajustar Parâmetros de Conexão
```json
"modbus": {
  "ip": "192.168.1.XX",    // IP do dispositivo (logger, para Deye/Sunsynk/Sofar)
  "porta": 502,             // Porta Modbus TCP (8899 para logger Solarman)
  "slave_id": 1,            // ID do slave Modbus
  ...
}
```

### 3. Configurar Registos
Cada registo representa um valor que será lido do dispositivo:

```json
{
  "nome": "Grid Power",           // Nome descritivo
  "endereco": 30005,              // Endereço do registo Modbus
  "tipo_registo": "holding",      // holding ou input
  "tamanho": "32-bit",            // 16-bit, 32-bit, 64-bit
  "tipo_dado": "int32",           // int16, uint16, int32, uint32, float32
  "endianess": "ABCD",            // Ordem dos bytes
  "escala": 0.001,                // Multiplicador
  "offset": 0,                    // Valor a adicionar após escala
  "ativo": true,                  // Ativar/desativar leitura
  "frequencia_ms": 1000,          // Intervalo de leitura
  "papel": "grid_power"           // Papel interno para o diverter
}
```

### 4. Mapear Papéis
Os papéis permitem ao diverter identificar para que serve cada registo:

| Papel | Descrição |
|-------|-----------|
| `grid_power` | **Essencial** - Potência da rede (+ = importar, - = exportar) |
| `pv_power` | Potência solar total |
| `battery_soc` | Estado de carga da bateria (%) |
| `battery_power` | Potência da bateria (+ = carregar, - = descarregar) |
| `load_power` | Consumo da casa |

## Tipos de Dados Suportados

### Tamanho e Tipo
| tamanho | tipo_dado | Descrição |
|---------|-----------|-----------|
| 16-bit | int16 | Inteiro com sinal (-32768 a 32767) |
| 16-bit | uint16 | Inteiro sem sinal (0 a 65535) |
| 32-bit | int32 | Inteiro 32-bit com sinal |
| 32-bit | uint32 | Inteiro 32-bit sem sinal |
| 32-bit | float32 | Ponto flutuante IEEE 754 |
| 64-bit | int64 | Inteiro 64-bit com sinal |
| 64-bit | float64 | Ponto flutuante 64-bit |

### Endianess (Ordem dos Bytes)
| Valor | Nome | Descrição |
|-------|------|-----------|
| AB | Big-endian 16-bit | Padrão Modbus |
| BA | Little-endian 16-bit | Byte invertido |
| ABCD | Big-endian 32-bit | Padrão para 32-bit |
| DCBA | Little-endian 32-bit | Todos os bytes invertidos |
| BADC | Mid-big-endian | Word swap |
| CDAB | Mid-little-endian | Byte+Word swap |

## Exemplos de Cálculo

### Com Escala
```
Valor Raw: 12345
Escala: 0.1
Resultado: 1234.5 (ex: kWh)
```

### Com Escala e Offset
```
Valor Raw: 1000
Escala: 0.1
Offset: -50
Resultado: (1000 × 0.1) + (-50) = 50
```

## Resolução de Problemas

### Valores Incorretos
1. Verificar endianess (experimentar ABCD vs DCBA)
2. Verificar escala (comum: 0.1, 0.01, 0.001)
3. Verificar tipo de dado (int vs uint)

### Sem Comunicação
1. Verificar IP e porta
2. Verificar slave_id
3. Verificar tipo_registo (holding vs input)
4. Aumentar timeout_ms

### Registos Específicos por Marca
Consultar documentação Modbus do fabricante ou usar templates pré-definidos.

---

*Última atualização: 27/02/2026*
