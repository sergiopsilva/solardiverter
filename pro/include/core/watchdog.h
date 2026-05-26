#ifndef WATCHDOG_H
#define WATCHDOG_H

#include <Arduino.h>

/**
 * @file watchdog.h
 * @brief Watchdog para resetar ESP32 em caso de hang
 */

class Watchdog {
public:
    Watchdog() = default;
    ~Watchdog() = default;
    
    /**
     * Inicializa o watchdog
     * @param timeout_ms Timeout em ms (ex: 10000 para 10s)
     */
    void init(uint32_t timeout_ms = 10000);
    
    /**
     * Alimentar o watchdog (chamar no loop)
     */
    void feed();
    
    /**
     * Desativar o watchdog
     */
    void disable();
    
    /**
     * Forçar reset
     */
    void forceReset();

private:
    uint32_t timeout_ms_ = 10000;
};

#endif // WATCHDOG_H
