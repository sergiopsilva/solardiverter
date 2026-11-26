#ifndef SYSTEM_STATE_H
#define SYSTEM_STATE_H

#include <Arduino.h>
#include "config.h"

/**
 * @file system_state.h
 * @brief Estado global do sistema
 */

struct SensorData {
    float temp_water = 0.0f; // Termoacumulador
    float temp_triac = 0.0f; // Triac
    float temp_env = 0.0f;   // Ambiente
    float temp_extra = 0.0f; // Sensor Extra
    float temp_extra2 = 0.0f; // Sensor Extra 2 (desbloqueado com ativação LITE)
    float temp_extra3 = 0.0f; // Sensor Extra 3 (desbloqueado com ativação LITE)
    uint32_t last_update_ms = 0;
    
    // Sensor health flags
    bool water_sensor_error = false;
    bool triac_sensor_error = false;
    bool env_sensor_error = false;
    bool extra_sensor_error = false;
    bool extra2_sensor_error = false;
    bool extra3_sensor_error = false;
    uint8_t sensors_found = 0;  // Number of sensors found at boot
};

struct PowerData {
    float solar_production_w = 0.0f;      // Potência solar (W)
    float grid_power_w = 0.0f;            // Potência da rede (>0 importa, <0 exporta)
    float battery_soc = 0.0f;             // SOC Bateria (%)
    float battery_power_w = 0.0f;         // Potência da bateria (+ carrega, - descarrega)
    float excess_power_w = 0.0f;          // Excedente calculado
    float load_power_w = 0.0f;            // Potência da carga
    bool  load_power_from_meter = false;  // true se lido do medidor real
    
    // Potências por fase (para sistemas trifásicos)
    float phase1_power_w = 0.0f;          // L1
    float phase2_power_w = 0.0f;          // L2
    float phase3_power_w = 0.0f;          // L3
    bool has_phase_data = false;          // True se o source fornece dados por fase
    float phase_margin_w = 0.0f;          // Margem disponível na fase do diverter
    
    uint32_t last_update_ms = 0;
};

struct SystemState {
    OperationMode mode = OperationMode::SAFE_MODE;
    LoadMode pwm_mode = LoadMode::OFF;        // Modo de controlo atual
    bool wifi_connected = false;
    bool mqtt_connected = false;
    bool restart_required = false;
    uint32_t restart_request_time = 0;
    bool config_dirty = false;           // Throttle flash writes from MQTT commands
    uint32_t config_dirty_time = 0;      // When config was last marked dirty
    uint8_t pwm_duty = 0;  // 0-255
    bool schedule_active = false; // Indicates if a schedule is currently overriding control
    bool min_temp_safety_active = false; // Indica se segurança de temp. mínima está activa
    bool data_timeout = false;           // True if no data received for DATA_TIMEOUT_MS
    bool thermal_cutoff = false;         // True if TRIAC overtemp protection is active
    bool schedule_sensor_fail = false;   // True if schedule uses temp sensor but sensor failed
    bool source_error = false;           // True if data source has communication errors
    uint8_t source_consecutive_failures = 0;  // Number of consecutive source read failures
    uint32_t last_http_served_ms = 0;     // Last time HTTP server served a request successfully
    bool lite_enabled = false;            // true após ativação LITE via Ed25519
    
    SensorData sensors;
    PowerData power;
    
    uint32_t uptime_ms = 0;
    uint32_t last_heartbeat_ms = 0;
};

// Estado global singleton
extern SystemState g_system_state;

#endif // SYSTEM_STATE_H
