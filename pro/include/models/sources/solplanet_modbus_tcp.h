#ifndef SOLPLANET_MODBUS_TCP_H
#define SOLPLANET_MODBUS_TCP_H

#include "models/sources/modbus_tcp_generic.h"

// ─────────────────────────────────────────────────────────────────────────────
// Solplanet / AISWEI — fontes Modbus TCP dedicadas
//
// Mapa oficial: MB001 "ASW GEN Modbus" (V2.1.3) e UM0058 "Ai-logger Modbus TCP"
// (V03). Endereços declarados em notação 3xxxx (input, FC04) / 4xxxx (holding,
// FC03); os offsets abaixo são os valores crus enviados no ADU.
// ─────────────────────────────────────────────────────────────────────────────

// Ai-Logger (logger de central): Modbus TCP, porta 9999 (configurável para 502
// no web UI do logger), unit ID 239. Todos os dados medidos são INPUT registers
// (FC04). Serve 1 cliente de cada vez; actualiza os inversores ~a cada 5 s.
//   PV   (site total) : reg 36100 — int32, W
//   Rede (contador)   : reg 36156 — SDM630 total power, float32 IEEE-754 big-endian, W
class SolplanetAiLoggerTCP : public ModbusTcpGenericSource {
public:
    SolplanetAiLoggerTCP(const char* ip, uint16_t port, uint8_t slave_id)
        : ModbusTcpGenericSource(ip, port > 0 ? port : 9999,
                                 slave_id > 0 ? slave_id : 239,
            36156,   // grid_reg — contador SDM630 no logger (float32, W)
            36100,   // pv_reg   — potência activa total do site (int32, W)
            1.0f,    // scale
            0, 0,    // soc / battery — não suportado pelo Ai-Logger
            false,   // battery_invert
            true,    // use_input_registers → FC04 (dados medidos)
            true,    // use_32bit
            false,   // swap_words
            false,   // soc_scale_10 (irrelevante)
            1,       // phase_count
            0, 0, 0, 0, 0,   // l2/l3/load regs
            -1, -1, -1, -1,  // FC por registo: herda global (FC04)
            true)            // grid_is_float32 — 36156 é IEEE-754 float
    {}
    const char* getName() const override { return "Solplanet Ai-Logger"; }
};

// Inversor Solplanet por RS-485 directo (9600 8N1, endereço por defeito 3) via
// adaptador RS485→TCP transparente (ex: Elfin-EW11, porta 502).
//   PV   : reg 1370 (31371) — potência activa AC, S32, INPUT  (FC04)
//   Rede : reg 1111 (41112) — contador SDM630 externo, S32, HOLDING (FC03)
class SolplanetDirectTCP : public ModbusTcpGenericSource {
public:
    SolplanetDirectTCP(const char* ip, uint16_t port, uint8_t slave_id)
        : ModbusTcpGenericSource(ip, port > 0 ? port : 502,
                                 slave_id > 0 ? slave_id : 3,
            1111,    // grid_reg — smart meter current power (holding, S32, W)
            1370,    // pv_reg   — active power AC (input, S32, W)
            1.0f,    // scale
            0, 0,    // soc / battery
            false,   // battery_invert
            false,   // global FC03 (holding)
            true,    // use_32bit
            false,   // swap_words
            false,   // soc_scale_10
            1,       // phase_count
            0, 0, 0, 0, 0,
            -1, 1, -1, -1,  // grid herda FC03; PV usa FC04 (input)
            false)          // grid não é float32
    {}
    const char* getName() const override { return "Solplanet RS-485 (TCP)"; }
};

// Inversor híbrido Solplanet/AISWEI com bateria (ex: Force H3) via RS-485
// (9600 8N1, endereço por defeito 3) com adaptador RS485→TCP.
//   PV      : reg 1370 (31371) — potência activa AC, S32, INPUT  (FC04)
//   Rede    : reg 1111 (41112) — contador SDM630 externo, S32, HOLDING (FC03)
//   Bateria : reg 1618 (31619) — potência S32, W, INPUT (FC04); positivo = carga
//   SOC     : reg 1621 (31622) — U16, INPUT (FC04), escala 0.01 (10000 = 100%)
class SolplanetHybridTCP : public ModbusTcpGenericSource {
public:
    SolplanetHybridTCP(const char* ip, uint16_t port, uint8_t slave_id)
        : ModbusTcpGenericSource(ip, port > 0 ? port : 502,
                                 slave_id > 0 ? slave_id : 3,
            1111,    // grid_reg — smart meter current power (holding, S32, W)
            1370,    // pv_reg   — active power AC (input, S32, W)
            1.0f,    // scale
            1621,    // soc_reg — battery SOC (input, U16, 0.01%)
            1618,    // battery_reg — battery power (input, S32, W)
            false,   // battery_invert — positivo = carga (convenção Solplanet)
            false,   // global FC03 (holding)
            true,    // use_32bit
            false,   // swap_words
            false,   // soc_scale_10 (divisor explícito abaixo)
            1,       // phase_count
            0, 0, 0, 0, 0,
            -1, 1, 1, 1,  // PV/SOC/bateria usam FC04 (input); grid FC03 (holding)
            false,        // grid não é float32
            100.0f)       // soc_divisor — 10000 raw = 100.0%
    {}
    const char* getName() const override { return "Solplanet Hybrid (RS-485 TCP)"; }
};

#endif
