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
