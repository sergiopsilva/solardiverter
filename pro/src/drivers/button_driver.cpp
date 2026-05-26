#include "drivers/button_driver.h"

void ButtonDriver::init() {
    pinMode(PIN_BUTTON, INPUT_PULLUP);
    current_state_ = digitalRead(PIN_BUTTON);
}

void ButtonDriver::update(uint32_t debounce_time_ms) {
    bool read_state = digitalRead(PIN_BUTTON);
    
    // Se leitura diferente do estado estável atual
    // INPUT_PULLUP: LOW = Pressionado, HIGH = Solto
    if (read_state != current_state_) {
        // Se é a primeira mudança, marca o tempo
        // Nota: last_change_ms_ é usado aqui como "tempo do início da instabilidade/mudança"
        // Mas para debounce correto, precisamos esperar que o estado fique estável
    }

    // Simplificação robusta de debounce
    static uint32_t last_debounce_time = 0;
    static bool last_reading = HIGH;

    if (read_state != last_reading) {
        last_debounce_time = millis();
    }
    last_reading = read_state;

    if ((millis() - last_debounce_time) > debounce_time_ms) {
        // Estado estável mudou
        if (read_state != current_state_) {
            bool old_state = current_state_;
            current_state_ = read_state;
            
            if (old_state == HIGH && current_state_ == LOW) {
                // Pressionou (Falling Edge)
                press_time_ms_ = millis(); // Usando press_time_ms_ para guardar o inicio (hack para não mudar header)
                press_detected_ = true;
                current_event_ = ButtonEvent::NONE;
            }
            else if (old_state == LOW && current_state_ == HIGH) {
                // Soltou (Rising Edge)
                uint32_t duration = millis() - press_time_ms_;
                
                if (duration > 10000) {
                    current_event_ = ButtonEvent::LONG_PRESS_10S;
                } else if (duration >= 2000) {
                    current_event_ = ButtonEvent::LONG_PRESS_2S;
                } else if (duration > 50) {
                    current_event_ = ButtonEvent::SHORT_PRESS;
                }
                press_time_ms_ = 0; // Reset
            }
        }
    }
}

ButtonEvent ButtonDriver::getEvent() {
    ButtonEvent evt = current_event_;
    current_event_ = ButtonEvent::NONE; // Consumir evento
    return evt;
}

bool ButtonDriver::wasPressed() {
    bool result = press_detected_;
    press_detected_ = false;
    return result;
}

bool ButtonDriver::isPressed() const {
    return !current_state_;  // LOW = pressionado
}
