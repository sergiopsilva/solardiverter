#ifndef PWM_DRIVER_H
#define PWM_DRIVER_H

#include <Arduino.h>
#include "pinout.h"
#include "config.h"

/**
 * @file pwm_driver.h
 * @brief Driver PWM multi-canal para controlo de cargas resistivas
 * 
 * Suporta 4 canais PWM independentes com:
 * - Frequência configurável por canal
 * - Desfasamento temporal entre canais
 * - Rampa suave
 */

// Estado de um canal PWM
struct PWMChannelState {
    uint8_t current_duty = 0;
    uint8_t target_duty = 0;
    uint32_t ramp_start_ms = 0;
    uint32_t ramp_duration_ms = 0;
    bool is_ramping = false;
    uint8_t start_duty = 0;
    float current_frequency = 10.0f;
    bool initialized = false;
};

class PWMDriver {
public:
    PWMDriver() = default;
    ~PWMDriver() = default;
    
    /**
     * Inicializa todos os canais PWM configurados
     */
    void init();
    
    /**
     * Inicializa um canal específico
     * @param channel Índice do canal (0-3)
     * @param frequency Frequência em Hz
     */
    void initChannel(uint8_t channel, float frequency = 10.0f);
    
    /**
     * Altera a frequência de um canal
     * @param channel Índice do canal (0-3)
     * @param frequency Nova frequência em Hz
     */
    void setFrequency(uint8_t channel, float frequency);
    
    /**
     * Define o duty cycle de um canal (0-255)
     * @param channel Índice do canal (0-3)
     * @param duty 0-255 (0% a 100%)
     */
    void setDuty(uint8_t channel, uint8_t duty);
    
    /**
     * Obtém o duty cycle atual de um canal
     */
    uint8_t getDuty(uint8_t channel) const;
    
    /**
     * Rampa suave até ao duty pretendido
     * @param channel Índice do canal (0-3)
     * @param target_duty Duty alvo (0-255)
     * @param ramp_time_ms Tempo total da rampa em ms
     */
    void rampDuty(uint8_t channel, uint8_t target_duty, uint32_t ramp_time_ms);
    
    /**
     * Atualiza todas as rampas (chamar frequentemente no loop)
     */
    void update();
    
    /**
     * Desativa um canal específico
     */
    void disableChannel(uint8_t channel);
    
    /**
     * Desativa todos os canais
     */
    void disableAll();
    
    /**
     * Obtém o pino de um canal
     */
    static uint8_t getChannelPin(uint8_t channel);
    
    /**
     * Obtém a frequência atual de um canal
     */
    float getFrequency(uint8_t channel) const;
    
    // === Métodos legacy para compatibilidade (operam no canal 0) ===
    void init(float frequency) { for (uint8_t i = 0; i < PWM_NUM_CHANNELS; i++) initChannel(i, frequency); }
    void setFrequency(float frequency) { setFrequency(0, frequency); }
    void setDuty(uint8_t duty) { setDuty(0, duty); }
    uint8_t getDuty() const { return getDuty(0); }
    void rampDuty(uint8_t target_duty, uint32_t ramp_time_ms) { rampDuty(0, target_duty, ramp_time_ms); }
    void disable() { disableChannel(0); }

private:
    PWMChannelState channels_[PWM_NUM_CHANNELS];
    
    /**
     * Atualiza a rampa de um canal específico
     */
    void updateChannel(uint8_t channel);
};

#endif // PWM_DRIVER_H
