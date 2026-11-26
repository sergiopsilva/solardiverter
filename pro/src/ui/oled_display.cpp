#include "ui/oled_display.h"
#include "core/pro_activation.h"
#include <Wire.h>

SystemDisplay::SystemDisplay() 
    : display_(0x3C, PIN_OLED_SDA, PIN_OLED_SCL) {
}

void SystemDisplay::init() {
    Serial.println("[OLED] Initializing I2C...");
    
    // Reset sequence for integrated OLED boards (Heltec/WiFi Kit 32)
    // This is required for boards with OLED RST connected to GPIO16
    Serial.println("[OLED] Reset sequence (GPIO16)...");
    pinMode(PIN_OLED_RST, OUTPUT);
    digitalWrite(PIN_OLED_RST, LOW);
    delay(50);
    digitalWrite(PIN_OLED_RST, HIGH);
    delay(50);
    
    Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
    
    Serial.println("[OLED] Initializing SSD1306 (0x3C)...");
    display_.init();
    display_.setContrast(255);
    display_.flipScreenVertically();
    display_.setFont(ArialMT_Plain_10);
    clear();
    display_.display();
    Serial.println("[OLED] Init complete.");
}

void SystemDisplay::clear() {
    display_.clear();
}

void SystemDisplay::refresh() {
    display_.display();
}

void SystemDisplay::drawSplash() {
    Serial.println("[OLED] Drawing Splash Screen...");
    clear();
    display_.setTextAlignment(TEXT_ALIGN_CENTER);
    display_.setFont(ArialMT_Plain_16);
    display_.drawString(64, 12, "SolarDiverter");
    
    display_.setFont(ArialMT_Plain_10);
    display_.drawString(64, 34, "ESP32-WROOM-32U");
    display_.drawString(64, 48, "Initializing...");
    
    display_.display();
}

// Helper para desenhar header comum
void SystemDisplay::drawHeader(const SystemState& state, const char* ip, const char* source_name, bool source_error) {
    display_.setFont(ArialMT_Plain_10);
    
    // Line 1: SolarDiverter (left)
    display_.setTextAlignment(TEXT_ALIGN_LEFT);
    display_.drawString(0, 0, "SolarDiverter");
    
    // Line 2: IP address (right) — separate line to avoid overlap with long IPs
    display_.setTextAlignment(TEXT_ALIGN_RIGHT);
    if (state.wifi_connected) {
        display_.drawString(128, 10, ip);
    } else {
        display_.drawString(128, 10, "No WiFi");
    }
    display_.drawHorizontalLine(0, 21, 128);
}

void SystemDisplay::drawStatusEnergy(const SystemState& state, const char* ip, const char* source_name, bool source_error) {
    clear();
    drawHeader(state, ip, source_name, source_error);

    char buf[24];

    // House Load Estimate = Solar + Grid - BatteryPower
    float house_power = state.power.solar_production_w + state.power.grid_power_w - state.power.battery_power_w;
    if(house_power < 0) house_power = 0;

    uint8_t duty_pct = (state.pwm_duty * 100) / 255;

    // --- Row 1: GRID | Source (y=23) ---
    display_.setTextAlignment(TEXT_ALIGN_LEFT);
    snprintf(buf, sizeof(buf), "GRID: %.0f", state.power.grid_power_w);
    display_.drawString(0, 23, buf);

    // Source name (cleaned/simplified) or TIMEOUT warning
    display_.setTextAlignment(TEXT_ALIGN_RIGHT);
    if (state.data_timeout) {
        // Blinking effect: show warning every other second
        if ((millis() / 500) % 2 == 0) {
            display_.drawString(128, 23, "TIMEOUT!");
        }
    } else if (source_error) {
        display_.drawString(128, 23, "ERR");
    } else {
        String name = String(source_name);
        name.replace(" TCP", "");
        name.replace(" Modbus", "");
        name.replace(" HTTP", "");
        name.replace(" SSE", "");
        name.replace(" RTU", "");
        if (name.length() > 10) name = name.substring(0, 10);
        display_.drawString(128, 23, name);
    }

    // --- Row 2: HOUSE | PWM (y=33) ---
    display_.setTextAlignment(TEXT_ALIGN_LEFT);
    snprintf(buf, sizeof(buf), "HOUSE: %.0f", house_power);
    display_.drawString(0, 33, buf);

    display_.setTextAlignment(TEXT_ALIGN_RIGHT);
    snprintf(buf, sizeof(buf), "PWM: %d%%", duty_pct);
    display_.drawString(128, 33, buf);

    // --- Row 3: SUN + Bar (y=43) ---
    int y_sun = 43;
    display_.setTextAlignment(TEXT_ALIGN_LEFT);
    snprintf(buf, sizeof(buf), "SUN: %.0f", state.power.solar_production_w);
    display_.drawString(0, y_sun, buf);

    // Progress bar after SUN text
    int bar_x = 58;
    int bar_w = 127 - bar_x;
    int bar_h = 8;
    int bar_y = y_sun + 1;

    display_.drawRect(bar_x, bar_y, bar_w, bar_h);
    if(duty_pct > 0) {
        int fill = (bar_w - 2) * duty_pct / 100;
        if(fill > 0) display_.fillRect(bar_x + 1, bar_y + 1, fill, bar_h - 2);
    }

    // --- Row 4: BAT | Mode (y=53) ---
    const char* mode_str = "OFF";
    if (state.pwm_mode == LoadMode::AUTO) mode_str = "AUTO";
    else if (state.pwm_mode == LoadMode::MANUAL) mode_str = "MAN";

    int y_bat = 53;
    display_.setTextAlignment(TEXT_ALIGN_LEFT);
    snprintf(buf, sizeof(buf), "BAT: %.0f%%", state.power.battery_soc);
    display_.drawString(0, y_bat, buf);

    display_.setTextAlignment(TEXT_ALIGN_RIGHT);
    // Show TRIAC HOT! warning with blinking when thermal cutoff is active
    if (state.thermal_cutoff) {
        if ((millis() / 500) % 2 == 0) {
            display_.drawString(128, y_bat, "TRIAC HOT!");
        }
    } else {
        snprintf(buf, sizeof(buf), "Mode: %s", mode_str);
        display_.drawString(128, y_bat, buf);
    }

    display_.display();
}

void SystemDisplay::drawStatusTemperatures(const SystemState& state, const char* ip, const char* source_name) {
    clear();
    drawHeader(state, ip, source_name, false);
    
    char buf[24];
    
    // Check for any sensor errors
    bool any_error = state.sensors.water_sensor_error || state.sensors.triac_sensor_error || 
                     state.sensors.env_sensor_error || state.sensors.extra_sensor_error;
    
    // --- Título (y=23) ---
    display_.setTextAlignment(TEXT_ALIGN_CENTER);
    display_.setFont(ArialMT_Plain_10);
    if (any_error && ((millis() / 500) % 2 == 0)) {
        display_.drawString(64, 23, "SENSOR ERROR!");
    } else {
        display_.drawString(64, 23, "TEMPERATURES");
    }
    
    // --- Water (y=34) ---
    display_.setFont(ArialMT_Plain_10);
    display_.setTextAlignment(TEXT_ALIGN_LEFT);
    display_.drawString(8, 34, "WATER:");
    display_.setTextAlignment(TEXT_ALIGN_RIGHT);
    if (state.sensors.water_sensor_error) {
        display_.drawString(120, 34, "ERR!");
    } else {
        snprintf(buf, sizeof(buf), "%.1f C", state.sensors.temp_water);
        display_.drawString(120, 34, buf);
    }
    
    // --- TRIAC (y=44) ---
    display_.setTextAlignment(TEXT_ALIGN_LEFT);
    display_.drawString(8, 44, "TRIAC:");
    display_.setTextAlignment(TEXT_ALIGN_RIGHT);
    if (state.sensors.triac_sensor_error) {
        display_.drawString(120, 44, "ERR!");
    } else {
        snprintf(buf, sizeof(buf), "%.1f C", state.sensors.temp_triac);
        display_.drawString(120, 44, buf);
    }

    // --- Footer (y=54) ---
    display_.setTextAlignment(TEXT_ALIGN_CENTER);
    display_.drawString(64, 54, "AlternativaIOT 2026");

    display_.display();
}

void SystemDisplay::drawStatus(const SystemState& state, const char* ip, const char* source_name, bool source_error) {
    // Mantido para compatibilidade - desenha ecrã de energia
    drawStatusEnergy(state, ip, source_name, source_error);
}

void SystemDisplay::drawAPMode(const char* ssid, const char* ip) {
    clear();
    display_.setTextAlignment(TEXT_ALIGN_CENTER);
    
    display_.setFont(ArialMT_Plain_10);
    display_.drawString(64, 0, "SETUP MODE (AP)");
    
    display_.drawHorizontalLine(0, 13, 128);
    
    display_.setFont(ArialMT_Plain_10);
    display_.drawString(64, 14, "WiFi:");
    
    display_.setFont(ArialMT_Plain_10); 
    display_.drawString(64, 24, ssid);
    
    display_.setFont(ArialMT_Plain_10);
    display_.drawString(64, 35, "Config IP:");
    
    display_.setFont(ArialMT_Plain_16); 
    display_.drawString(64, 45, ip);
    
    display_.display();
}

void SystemDisplay::drawError(const char* error_msg) {
    clear();
    display_.setFont(ArialMT_Plain_10);
    display_.setTextAlignment(TEXT_ALIGN_CENTER);
    display_.drawString(64, 20, "INFO");
    
    display_.setTextAlignment(TEXT_ALIGN_LEFT);
    display_.setFont(ArialMT_Plain_10);
    // Quebra de linhas do erro se necessário
    display_.drawString(0, 40, error_msg);
    
    display_.display();
}

void SystemDisplay::drawInfoPage(const SystemState& state, const char* ip) {
    clear();
    display_.setFont(ArialMT_Plain_10);
    display_.setTextAlignment(TEXT_ALIGN_CENTER);
    display_.drawString(64, 0, "SolarDiverter INFO");
    display_.drawHorizontalLine(0, 12, 128);

    // Chip ID
    char chip_id[13];
    get_chip_id_hex(chip_id);
    display_.setTextAlignment(TEXT_ALIGN_LEFT);
    display_.drawString(0, 16, "Chip ID:");
    display_.setFont(ArialMT_Plain_16);
    display_.setTextAlignment(TEXT_ALIGN_CENTER);
    display_.drawString(64, 28, chip_id);

    // PRO status
    display_.setFont(ArialMT_Plain_10);
    display_.setTextAlignment(TEXT_ALIGN_CENTER);
    if (state.pro_enabled) {
        display_.drawString(64, 48, "PRO ATIVADO");
    } else {
        display_.drawString(64, 48, "PRO NAO ATIVADO");
    }

    display_.display();
}

void SystemDisplay::displayOn() {
    display_.displayOn();
}

void SystemDisplay::displayOff() {
    display_.displayOff();
}

void SystemDisplay::drawBoost(const SystemState& state) {
    clear();
    char buf[24];

    // Header
    display_.setFont(ArialMT_Plain_10);
    display_.setTextAlignment(TEXT_ALIGN_CENTER);
    display_.drawString(64, 0, "\u26A1 BOOST ACTIVO");
    display_.drawHorizontalLine(0, 12, 128);

    // Duty % large
    display_.setFont(ArialMT_Plain_16);
    snprintf(buf, sizeof(buf), "%d%%", state.boost_duty_pct);
    display_.drawString(64, 16, buf);

    // Progress bar
    int bar_x = 4, bar_w = 120, bar_h = 8, bar_y = 34;
    display_.drawRect(bar_x, bar_y, bar_w, bar_h);
    int fill = (bar_w - 2) * state.boost_duty_pct / 100;
    if (fill > 0) display_.fillRect(bar_x + 1, bar_y + 1, fill, bar_h - 2);

    // Time remaining
    display_.setFont(ArialMT_Plain_10);
    if (state.boost_end_ms > millis()) {
        uint32_t rem_s = (state.boost_end_ms - millis()) / 1000;
        uint32_t h = rem_s / 3600, m = (rem_s % 3600) / 60, s = rem_s % 60;
        if (h > 0) snprintf(buf, sizeof(buf), "Resto: %uh %um", h, m);
        else if (m > 0) snprintf(buf, sizeof(buf), "Resto: %um %02us", m, s);
        else snprintf(buf, sizeof(buf), "Resto: %us", s);
    } else {
        snprintf(buf, sizeof(buf), "Resto: --");
    }
    display_.setTextAlignment(TEXT_ALIGN_CENTER);
    display_.drawString(64, 46, buf);

    display_.display();
}
