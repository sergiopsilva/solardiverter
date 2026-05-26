#include "drivers/led_driver.h"

void LEDDriver::init() {
    pinMode(PIN_LED_STATUS, OUTPUT);
    digitalWrite(PIN_LED_STATUS, LOW);
    is_on_ = false;
}

void LEDDriver::on() {
    digitalWrite(PIN_LED_STATUS, HIGH);
    is_on_ = true;
    is_blinking_ = false;
}

void LEDDriver::off() {
    digitalWrite(PIN_LED_STATUS, LOW);
    is_on_ = false;
    is_blinking_ = false;
}

void LEDDriver::blink(uint32_t period_ms) {
    blink_period_ms_ = period_ms;
    last_toggle_ms_ = millis();
    is_blinking_ = true;
}

void LEDDriver::heartbeat() {
    on();
    // Será alternado no update()
    last_toggle_ms_ = millis();
    blink_period_ms_ = 100;
    is_blinking_ = true;
}

void LEDDriver::update() {
    if (!is_blinking_) {
        return;
    }
    
    uint32_t elapsed = millis() - last_toggle_ms_;
    uint32_t half_period = blink_period_ms_ / 2;
    
    if (elapsed >= half_period) {
        // Alternar
        is_on_ = !is_on_;
        digitalWrite(PIN_LED_STATUS, is_on_ ? HIGH : LOW);
        last_toggle_ms_ = millis();
    }
}
