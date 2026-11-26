#ifndef SYSTEM_CORE_H
#define SYSTEM_CORE_H

#include <Arduino.h>
#include "config.h"
#include "system_state.h"
#include "pinout.h"

// Drivers
#include "drivers/pwm_driver.h"
#include "drivers/temperature_sensor.h"
#include "drivers/led_driver.h"
#include "drivers/button_driver.h"
#include "drivers/relay_driver.h"

// UI
#include "ui/oled_display.h"

// Comunicações
#include "comms/wifi_manager.h"
#include "comms/mqtt_manager.h"
#include "comms/http_server.h"
#include "comms/shelly_em.h"
#include "comms/shelly_3em.h"
#include "comms/inverter.h"
#include "comms/duck_dns.h"
#include "models/energy_source.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>

// Tasks
#include "tasks/load_control.h"
#include "core/watchdog.h"

/**
 * @file system_core.h
 * @brief Núcleo central do sistema SolarDiverter
 */

enum class DisplayPage {
    ENERGY,      // Ecrã principal com energia
    TEMPERATURES, // Ecrã de temperaturas
    INFO,         // Ecrã de info (Chip ID, PRO status)
    BOOST         // Ecrã de BOOST (auto-shown when boost active)
};

class SystemCore {
public:
    SystemCore() = default;
    ~SystemCore() = default;
    
    /**
     * Inicializa todo o sistema
     */
    void begin();
    
    /**
     * Loop principal (chamar em setup())
     */
    void run();
    
    /**
     * Obtém referência ao estado global
     */
    SystemState& getState() { return g_system_state; }
    
    /**
     * Get JSON array of found sensors
     */
    String getSensorsJson();

    /**
     * Rescan OneWire bus and return updated JSON array of found sensors
     */
    String rescanSensors();

    /**
     * Muda de modo de operação
     */
    void setMode(OperationMode mode);

private:
    // Drivers
    PWMDriver pwm_driver_;
    TemperatureSensor temp_sensor_;
    LEDDriver led_driver_;
    ButtonDriver button_driver_;
    RelayDriver relay_driver_;
    
    // UI
    SystemDisplay oled_;
    
    // Comunicações
    WiFiManager wifi_mgr_;
    MQTTManager mqtt_mgr_;
    HTTPServer http_server_;
    DuckDNSUpdater duck_dns_;
    
    // Medidores de energia
    ShellyEM shelly_em_;
    Shelly3EM shelly_3em_;
    Inverter inverter_;
    EnergySource* energy_source_ = nullptr;
    EnergySource* energy_source_pv_[2] = { nullptr, nullptr }; // PRO: secondary PV readers
    EnergySource* energy_source_battery_ = nullptr;             // PRO: AC-coupled battery source

    // Load meter: medidor externo em série com o diverter
    struct LoadMeterState {
        float power_w     = 0.0f;
        bool  valid       = false;
        uint8_t failures  = 0;
        uint32_t last_ok_ms = 0;
    } load_meter_state_;
    
    // Tarefas
    LoadControl load_ctrl_;
    Watchdog watchdog_;

public:
    MQTTManager& getMQTTManager() { return mqtt_mgr_; }
    PWMDriver& getPWMDriver() { return pwm_driver_; }
    TemperatureSensor& getTempSensor() { return temp_sensor_; }
    void reinitSource() { setupSource(); }

private:
    // Configuração
    SystemConfig config_;
    
    // Estados internos
    uint32_t last_update_ms_ = 0;
    uint32_t last_interaction_ms_ = 0;
    bool is_display_on_ = true;
    uint32_t heartbeat_counter_ = 0;
    bool display_update_needed_ = true;
    DisplayPage current_display_page_ = DisplayPage::ENERGY;
    
    // Métodos privados
    void initHardware();
    void initNetwork();
    void initServices();
    void handleButtonInput();
    void setupSource();
    void updateSensors();
    void updatePower();
    void updateLoadMeter();  // Poll load meter externo
    void updateDisplay();
    void updateMQTT();
    void updateDuckDNS();
};

#endif // SYSTEM_CORE_H
