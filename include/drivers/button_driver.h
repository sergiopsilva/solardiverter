#ifndef BUTTON_DRIVER_H
#define BUTTON_DRIVER_H

#include <Arduino.h>
#include "pinout.h"

/**
 * @file button_driver.h
 * @brief Driver para botão físico com debounce
 */

enum class ButtonEvent {
    NONE,
    SHORT_PRESS,
    LONG_PRESS_2S,   // Fires at >= 2000ms hold
    LONG_PRESS_10S
};

class ButtonDriver {
public:
    ButtonDriver() = default;
    ~ButtonDriver() = default;
    
    /**
     * Inicializa o botão (INPUT_PULLUP)
     */
    void init();
    
    /**
     * Atualizar estado do botão (chamar frequentemente)
     * @param debounce_time_ms Tempo de debounce em ms
     */
    void update(uint32_t debounce_time_ms = 50);
    
    /**
     * Obter último evento detectado (consome o evento)
     */
    ButtonEvent getEvent();

    /**
     * Verificar se houve um clique (edge de LOW para HIGH) 
     * Mantido para compatibilidade, melhor usar getEvent()
     */
    bool wasPressed();
    
    /**
     * Verificar se o botão está atualmente pressionado
     */
    bool isPressed() const;
    
    /**
     * Tempo de pressão contínua em ms
     */
    uint32_t getPressTime() const { return press_time_ms_; }

private:
    bool current_state_ = true;
    uint32_t press_time_ms_ = 0;
    bool press_detected_ = false;
    ButtonEvent current_event_ = ButtonEvent::NONE;
};

#endif // BUTTON_DRIVER_H
