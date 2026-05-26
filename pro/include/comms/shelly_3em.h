#ifndef SHELLY_3EM_H
#define SHELLY_3EM_H

#include <Arduino.h>
#include <WiFiClient.h>
#include <ArduinoJson.h>
#include "config.h"

/**
 * @file shelly_3em.h
 * @brief Driver para Shelly 3EM (3 fases)
 */

class Shelly3EM {
public:
    Shelly3EM() = default;
    ~Shelly3EM() = default;
    
    /**
     * Inicializa o driver Shelly 3EM
     */
    void init(const Shelly3EMConfig& config);
    
    /**
     * Faz polling de dados do Shelly 3EM via HTTP
     */
    bool poll();
    
    /**
     * Obtém a potência média das 3 fases (W)
     */
    float getAveragePower() const { return avg_power_; }
    
    /**
     * Obtém potência de cada fase
     */
    float getPhase1Power() const { return phase1_power_; }
    float getPhase2Power() const { return phase2_power_; }
    float getPhase3Power() const { return phase3_power_; }

private:
    Shelly3EMConfig config_;
    float phase1_power_ = 0.0f;
    float phase2_power_ = 0.0f;
    float phase3_power_ = 0.0f;
    float avg_power_ = 0.0f;
    uint32_t last_poll_ms_ = 0;
    uint8_t consecutive_failures_ = 0;
};

#endif // SHELLY_3EM_H
