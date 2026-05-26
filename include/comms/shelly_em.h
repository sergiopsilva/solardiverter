#ifndef SHELLY_EM_H
#define SHELLY_EM_H

#include <Arduino.h>
#include <WiFiClient.h>
#include <ArduinoJson.h>
#include "config.h"

/**
 * @file shelly_em.h
 * @brief Driver para Shelly EM (leitura de potência importada/exportada)
 */

class ShellyEM {
public:
    ShellyEM() = default;
    ~ShellyEM() = default;
    
    /**
     * Inicializa o driver Shelly EM
     */
    void init(const ShellyEMConfig& config);
    
    /**
     * Faz polling de dados do Shelly EM via HTTP
     */
    bool poll();
    
    /**
     * Obtém a potência do canal 0 (Grid)
     */
    float getPower0() const { return power_ch0_; }
    
    /**
     * Obtém a potência do canal 1 (Solar/Outro)
     */
    float getPower1() const { return power_ch1_; }
    
    /**
     * Obtém a potência líquida do canal 0 (compatibilidade)
     */
    float getNetPower() const { return power_ch0_; }

private:
    ShellyEMConfig config_;
    float power_ch0_ = 0.0f;
    float power_ch1_ = 0.0f;
    uint32_t last_poll_ms_ = 0;
    uint8_t consecutive_failures_ = 0;
};

#endif // SHELLY_EM_H
