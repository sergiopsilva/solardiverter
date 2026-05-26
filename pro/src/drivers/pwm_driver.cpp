#include "drivers/pwm_driver.h"

// Pinos PWM definidos em pinout.h
static const uint8_t PWM_PINS[PWM_NUM_CHANNELS] = {PIN_PWM_1, PIN_PWM_2, PIN_PWM_3, PIN_PWM_4};

void PWMDriver::init() {
    // Inicializar todos os canais com frequência default
    for (uint8_t i = 0; i < PWM_NUM_CHANNELS; i++) {
        initChannel(i, 10.0f);
    }
}

void PWMDriver::initChannel(uint8_t channel, float frequency) {
    if (channel >= PWM_NUM_CHANNELS) return;
    
    // Configurar timer/canal LEDC
    // Cada canal usa seu próprio timer para frequência independente
    ledcSetup(PWM_CHANNELS[channel], frequency, PWM_RESOLUTION);
    ledcAttachPin(PWM_PINS[channel], PWM_CHANNELS[channel]);
    ledcWrite(PWM_CHANNELS[channel], 0);
    
    channels_[channel].current_duty = 0;
    channels_[channel].current_frequency = frequency;
    channels_[channel].initialized = true;
    channels_[channel].is_ramping = false;
}

void PWMDriver::setFrequency(uint8_t channel, float frequency) {
    if (channel >= PWM_NUM_CHANNELS) return;
    
    ledcSetup(PWM_CHANNELS[channel], frequency, PWM_RESOLUTION);
    ledcWrite(PWM_CHANNELS[channel], channels_[channel].current_duty);
    channels_[channel].current_frequency = frequency;
}

void PWMDriver::setDuty(uint8_t channel, uint8_t duty) {
    if (channel >= PWM_NUM_CHANNELS) return;
    
    channels_[channel].current_duty = duty;
    ledcWrite(PWM_CHANNELS[channel], duty);
    channels_[channel].is_ramping = false;
}

uint8_t PWMDriver::getDuty(uint8_t channel) const {
    if (channel >= PWM_NUM_CHANNELS) return 0;
    return channels_[channel].current_duty;
}

void PWMDriver::rampDuty(uint8_t channel, uint8_t target_duty, uint32_t ramp_time_ms) {
    if (channel >= PWM_NUM_CHANNELS) return;
    
    channels_[channel].target_duty = target_duty;
    channels_[channel].ramp_duration_ms = ramp_time_ms;
    channels_[channel].ramp_start_ms = millis();
    channels_[channel].start_duty = channels_[channel].current_duty;
    channels_[channel].is_ramping = true;
}

void PWMDriver::update() {
    for (uint8_t i = 0; i < PWM_NUM_CHANNELS; i++) {
        if (channels_[i].initialized) {
            updateChannel(i);
        }
    }
}

void PWMDriver::updateChannel(uint8_t channel) {
    if (!channels_[channel].is_ramping) return;
    
    uint32_t elapsed = millis() - channels_[channel].ramp_start_ms;
    
    if (elapsed >= channels_[channel].ramp_duration_ms) {
        // Rampa completa
        setDuty(channel, channels_[channel].target_duty);
        return;
    }
    
    // Interpolação linear
    float progress = static_cast<float>(elapsed) / static_cast<float>(channels_[channel].ramp_duration_ms);
    int16_t diff = static_cast<int16_t>(channels_[channel].target_duty) - static_cast<int16_t>(channels_[channel].start_duty);
    int16_t interpolated = static_cast<int16_t>(channels_[channel].start_duty) + static_cast<int16_t>(diff * progress);
    
    // Clamp para 0-255
    if (interpolated < 0) interpolated = 0;
    if (interpolated > 255) interpolated = 255;
    uint8_t new_duty = static_cast<uint8_t>(interpolated);
    
    ledcWrite(PWM_CHANNELS[channel], new_duty);
    channels_[channel].current_duty = new_duty;
}

void PWMDriver::disableChannel(uint8_t channel) {
    if (channel >= PWM_NUM_CHANNELS) return;
    
    ledcWrite(PWM_CHANNELS[channel], 0);
    channels_[channel].current_duty = 0;
    channels_[channel].is_ramping = false;
}

void PWMDriver::disableAll() {
    for (uint8_t i = 0; i < PWM_NUM_CHANNELS; i++) {
        disableChannel(i);
    }
}

uint8_t PWMDriver::getChannelPin(uint8_t channel) {
    if (channel >= PWM_NUM_CHANNELS) return 0;
    return PWM_PINS[channel];
}

float PWMDriver::getFrequency(uint8_t channel) const {
    if (channel >= PWM_NUM_CHANNELS) return 0;
    return channels_[channel].current_frequency;
}
