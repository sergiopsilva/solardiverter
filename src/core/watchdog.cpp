#include "core/watchdog.h"
#include <esp_task_wdt.h>

void Watchdog::init(uint32_t timeout_ms) {
    timeout_ms_ = timeout_ms;
    // ESP32 tem watchdog integrado
    esp_task_wdt_init(timeout_ms_ / 1000, true);
    esp_task_wdt_add(NULL);  // Adicionar task atual ao watchdog
}

void Watchdog::feed() {
    esp_task_wdt_reset();
}

void Watchdog::disable() {
    esp_task_wdt_delete(NULL);
}

void Watchdog::forceReset() {
    // Esperar timeout do watchdog
    while (true) {
        delay(1000);
    }
}
