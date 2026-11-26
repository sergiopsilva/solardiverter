# Integração Genérica Modbus TCP

Este sistema permite agora a integração com qualquer Inversor Solar ou Medidor de Energia que suporte **Modbus TCP**, sem necessidade de alterar o código (firmware).

## Como Configurar

1. Aceda à interface Web (separador **Power** ou **Config**).
2. Na secção "Energy Reader / Inverter", selecione uma das opções:
   - **Huawei** (Preset para inversores SUN2000 com Dongle/WLAN)
   - **SolarEdge** (Preset para implementação SunSpec padrão)
   - **SMA** (Preset para Sunny Boy / Tripower)
   - **Genérico** (Para configuração manual total)

## Configuração Manual (Genérico)

Se selecionar **Genérico**, deverá preencher os seguintes campos avançados:

- **IP Address**: O endereço IP do inversor.
- **Port**: Normalmente 502.
- **Modbus ID (Slave)**: O ID do escravo Modbus (geralmente 1, ou 126, ou 200).
- **Grid Power Register**: O endereço do registo que contém a potência da rede (Active Power).
    - Deve ser um valor `float` ou `int32` (2 registos).
    - O sistema lê 2 registos (32-bit).
- **Scale Factor**: Multiplicador para converter o valor lido em Watts reais.
    - Exemplo: Se o inversor devolve `15000` para 1500W, use `0.1`.
    - Exemplo: Se devolve kW (ex: `1.5`), use `1000`.
- **PV Power Register**: (Opcional) O endereço do registo da produção solar.

## Notas Técnicas

- A implementação usa "Read Holding Registers" (Função 0x03).
- Assume registos de 32-bit (2 registos consecutivos).
- Big-Endian é o padrão assumido.

## Logger Solarman — protocolo V5 (Deye / Sunsynk / Sofar LSW-3)

Os inversores **Deye / Sunsynk** (e Sofar com logger LSW-3) ligam-se ao **datalogger Solarman** na porta **8899**, que **não aceita Modbus TCP puro** — fala o protocolo proprietário **Solarman V5** (por isso a app Solarman funciona e um cliente Modbus TCP normal fica "ligado mas sem leituras").

### Como configurar (build 7+)

1. Na secção "Energy Reader / Inverter", selecione **Deye / Sunsynk** e o modelo.
2. Preencha o **IP do logger** (visível no router — DHCP) e a porta **8899** (automática).
3. Na secção **"Logger Solarman (protocolo V5)"** que aparece automaticamente:
   - Ative **"Usar protocolo Solarman V5"** (já vem ativo).
   - Preencha o **Nº de Série do LOGGER** (não do inversor) — visível na app Solarman (informação do dispositivo) ou na página web do logger (http://IP-do-logger, login admin/admin, "Device serial number").
4. **Modbus ID = 1** (endereço do inversor no barramento RS-485 do logger).
5. Registos (16-bit, holding FC03) — aplicados pelo preset:
   - Grid Power = 169 (int16) · PV Power = 186 · Battery SOC = 184 (%) · Battery Power = 190 (int16) · Load Power = 178

### Detalhes do protocolo V5 (implementação)

- Pedido: `A5 | len(2, LE) | ctrl 0x4510 | seq(2) | SN logger(4, LE) | frametype 0x02 | sensortype | 3×time | frame Modbus RTU + CRC16 | checksum(1) | 15`
- Resposta: `ctrl 0x1510`, RTU a partir do offset 25; valida checksum, sequência e SN; tolera keep-alives (`0x4710`) e CRC RTU duplicado.
- Referência: `pysolarmanv5` (jmccrohan) — `docs/solarmanv5_protocol.rst`.
- Mapa de registos validado no **SUN-6K-SG05LP1-EU-AM2-P** (protocolo 0x0201) contra o documento oficial Deye V1.19 e `VMrenato/homeassistant-deye-tcan485-esphome`.

### Notas

- O logger aceita **1 cliente TCP** de cada vez; se a app Solarman estiver aberta no telemóvel, o SolarDiverter reconecta automaticamente quando ela fecha.
- O **Modbus Scanner** da UI continua a usar Modbus TCP puro (não funciona contra o logger Solarman).
- Suporte apenas na variante **PRO** (firmware 2.0.0-pro build 7+); a LITE não implementa `modbus_generic`.
