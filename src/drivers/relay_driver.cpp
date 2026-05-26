#include "drivers/relay_driver.h"

void RelayDriver::init() {
    for (int i = 0; i < RELAY_COUNT; ++i) {
        pinMode(relay_pins_[i], OUTPUT);
        digitalWrite(relay_pins_[i], LOW);
        relay_states_[i] = false;
    }
}

void RelayDriver::on(RelayIndex relay) {
    if (relay < RELAY_COUNT) {
        digitalWrite(relay_pins_[relay], HIGH);
        relay_states_[relay] = true;
    }
}

void RelayDriver::off(RelayIndex relay) {
    if (relay < RELAY_COUNT) {
        digitalWrite(relay_pins_[relay], LOW);
        relay_states_[relay] = false;
    }
}

void RelayDriver::toggle(RelayIndex relay) {
    if (relay < RELAY_COUNT) {
        relay_states_[relay] ? off(relay) : on(relay);
    }
}

bool RelayDriver::isOn(RelayIndex relay) const {
    return (relay < RELAY_COUNT) ? relay_states_[relay] : false;
}

void RelayDriver::allOff() {
    for (int i = 0; i < RELAY_COUNT; ++i) {
        off(static_cast<RelayIndex>(i));
    }
}
