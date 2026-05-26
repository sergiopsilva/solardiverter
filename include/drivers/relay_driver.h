#ifndef RELAY_DRIVER_H
#define RELAY_DRIVER_H

#include <Arduino.h>
#include "pinout.h"

/**
 * @file relay_driver.h
 * @brief Driver para relés digitais (GPIOs 12, 13, 14, 27)
 */

class RelayDriver {
public:
    enum RelayIndex {
        RELAY_1 = 0,
        RELAY_2 = 1,
        RELAY_3 = 2,
        RELAY_4 = 3,
        RELAY_COUNT = 4
    };
    
    RelayDriver() = default;
    ~RelayDriver() = default;
    
    /**
     * Inicializa todos os relés
     */
    void init();
    
    /**
     * Liga um relé
     */
    void on(RelayIndex relay);
    
    /**
     * Desliga um relé
     */
    void off(RelayIndex relay);
    
    /**
     * Alterna estado de um relé
     */
    void toggle(RelayIndex relay);
    
    /**
     * Obtém estado de um relé
     */
    bool isOn(RelayIndex relay) const;
    
    /**
     * Desliga todos os relés
     */
    void allOff();

private:
    const uint8_t relay_pins_[RELAY_COUNT] = {
        PIN_RELAY_1, PIN_RELAY_2, PIN_RELAY_3, PIN_RELAY_4
    };
    bool relay_states_[RELAY_COUNT] = {false, false, false, false};
};

#endif // RELAY_DRIVER_H
