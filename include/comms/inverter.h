#ifndef INVERTER_H
#define INVERTER_H

#include <Arduino.h>
#include <ModbusMaster.h>
#include "config.h"
#include "pinout.h"

/**
 * @file inverter.h
 * @brief Driver para inversores solares via Modbus RTU
 */

class Inverter {
public:
    Inverter();
    ~Inverter() = default;
    
    /**
     * Inicializa o driver do inversor (UART secundária)
     */
    void init(const InversorConfig& config);
    
    /**
     * Faz polling de dados do inversor via Modbus
     */
    bool poll();
    
    /**
     * Obtém a potência de produção solar (W)
     */
    float getSolarProduction() const { return solar_production_w_; }
    
    /**
     * Status do comunicação Modbus
     */
    bool isConnected() const { return connected_; }

private:
    ModbusMaster mb_;
    InversorConfig config_;
    float solar_production_w_ = 0.0f;
    bool connected_ = false;
    uint32_t last_poll_ms_ = 0;
    uint8_t consecutive_errors_ = 0;  // Para reset serial após múltiplos erros
};

#endif // INVERTER_H
