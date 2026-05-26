#ifndef LED_DRIVER_H
#define LED_DRIVER_H

#include <Arduino.h>
#include "pinout.h"

/**
 * @file led_driver.h
 * @brief Driver para LED de status (GPIO 2)
 */

class LEDDriver {
public:
    LEDDriver() = default;
    ~LEDDriver() = default;
    
    /**
     * Inicializa o LED de status
     */
    void init();
    
    /**
     * LED aceso (modo normal)
     */
    void on();
    
    /**
     * LED apagado
     */
    void off();
    
    /**
     * Piscar o LED (modo Safe Mode)
     * @param period_ms Período total do piscar em ms
     */
    void blink(uint32_t period_ms = 500);
    
    /**
     * Heartbeat (um pulso rápido)
     */
    void heartbeat();
    
    /**
     * Atualizar estado do LED (chamar no loop)
     */
    void update();

private:
    bool is_on_ = false;
    uint32_t blink_period_ms_ = 0;
    uint32_t last_toggle_ms_ = 0;
    bool is_blinking_ = false;
};

#endif // LED_DRIVER_H
