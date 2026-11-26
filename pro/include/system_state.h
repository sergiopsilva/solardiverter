#ifndef SYSTEM_STATE_H
#define SYSTEM_STATE_H

#include <Arduino.h>
#include "config.h"

/**
 * @file system_state.h
 * @brief Estado global do sistema
 */

// Constantes para histórico de energia
#define ENERGY_HOURLY_SLOTS 48
#define ENERGY_DAILY_SLOTS 30
#define SOC_HISTORY_SLOTS 48     // 48 amostras × 30min = 24h
#define POWER_HISTORY_SLOTS 192  // 192 amostras × 15min = 48h

struct SensorData {
    float temp_water = 0.0f; // Termoacumulador
    float temp_triac = 0.0f; // Triac
    float temp_env = 0.0f;   // Ambiente
    float temp_extra = 0.0f;  // Sensor Extra (por endereço)
    float temp_extra2 = 0.0f; // Sensor Extra 2
    float temp_extra3 = 0.0f; // Sensor Extra 3
    float temp_extra4 = 0.0f; // Sensor Extra 4 (v1.3.0)
    float temp_extra5 = 0.0f; // Sensor Extra 5 (v1.3.0)
    uint32_t last_update_ms = 0;
    
    // Sensor health flags
    bool water_sensor_error = false;
    bool triac_sensor_error = false;
    bool env_sensor_error = false;
    bool extra_sensor_error = false;
    bool extra2_sensor_error = false;
    bool extra3_sensor_error = false;
    bool extra4_sensor_error = false;
    bool extra5_sensor_error = false;
    uint8_t sensors_found = 0;  // Number of sensors found at boot
};

struct PowerData {
    float solar_production_w = 0.0f;      // Potência solar (W)
    float grid_power_w = 0.0f;            // Potência da rede (>0 importa, <0 exporta)
    float source_grid_w = 0.0f;           // Leitura própria da fonte principal (pinça/canal 1 = rede)
    float source_pv_w = 0.0f;             // Leitura própria da fonte principal (pinça/canal 2 = PV)
    float battery_soc = 0.0f;             // SOC Bateria (%)
    float battery_power_w = 0.0f;         // Potência da bateria (+ carrega, - descarrega)
    float excess_power_w = 0.0f;          // Excedente calculado
    float load_power_w = 0.0f;            // Potência da carga (diverter, estimativa via PWM)
    bool  load_power_from_meter = false;  // true quando load_power_w vem do medidor externo real
    float house_power_w = 0.0f;           // Consumo total casa (direto do source, e.g. Victron reg 817)
    
    // Potências por fase (para sistemas trifásicos)
    float phase1_power_w = 0.0f;          // L1
    float phase2_power_w = 0.0f;          // L2
    float phase3_power_w = 0.0f;          // L3
    bool has_phase_data = false;          // True se o source fornece dados por fase
    float phase_margin_w = 0.0f;          // Margem disponível na fase do diverter
    
    // Secondary PV sources (PRO)
    float pv1_power_w = 0.0f;
    float pv2_power_w = 0.0f;
    bool pv1_error = false;
    bool pv2_error = false;
    bool pv1_fresh = false;
    bool pv2_fresh = false;

    // AC-coupled battery source (PRO)
    bool ac_battery_error = false;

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
    uint32_t last_http_served_ms = 0;  // Last time HTTP /status was served (web watchdog)
    bool pro_enabled = false;            // True if PRO activation is valid
    
    // MQTT Boost state
    bool boost_active = false;
    uint32_t boost_end_ms = 0;           // millis() when boost expires
    uint8_t boost_duty = 0;              // PWM duty during boost (0-255)
    LoadMode boost_prev_mode = LoadMode::OFF;  // Mode to restore after boost expires
    uint16_t boost_duration_min = 60;    // Default boost duration (minutes) for HA
    uint8_t boost_duty_pct = 80;         // Default boost duty (%) for HA

    // Per-channel BOOST timer runtime state (v1.4.0+)
    uint32_t ch_boost_started_ms[4] = {0, 0, 0, 0}; // millis() when each channel BOOST started (0=not started)
    LoadMode ch_boost_prev_mode[4] = {LoadMode::OFF, LoadMode::OFF, LoadMode::OFF, LoadMode::OFF}; // mode before BOOST (for restore on expiry)
    
    // Tariff state
    TariffPeriod current_tariff_period = TariffPeriod::UNKNOWN;
    bool tariff_heating_active = false;  // Tarifário está a forçar aquecimento
    
    // Energy history (accumulated in RAM, saved periodically to NVS)
    float energy_accumulator_wh = 0.0f;       // Current hour accumulator (Wh)
    float energy_today_wh = 0.0f;             // Today total (Wh)
    float hourly_energy_wh[ENERGY_HOURLY_SLOTS] = {0}; // Last 48 hours (Wh per hour)
    uint8_t hourly_index = 0;                  // Current write position
    bool hourly_filled = false;                // True after first 48h
    float daily_energy_wh[ENERGY_DAILY_SLOTS] = {0};   // Last 30 days (Wh per day)
    uint8_t daily_index = 0;
    bool daily_filled = false;
    uint8_t last_hour = 255;                   // Track hour changes (0-23)
    uint8_t last_day = 255;                    // Track day changes (1-31)
    uint32_t last_energy_save_ms = 0;          // Last NVS save timestamp
    
    // Battery SOC history (every 30min for 24h, -1 = no data)
    float soc_history[SOC_HISTORY_SLOTS] = {
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1
    };
    uint8_t soc_history_index = 0;
    bool soc_history_filled = false;
    uint32_t last_soc_record_ms = 0;

    // Power histories (every 15min for 48h) — shared index/filled
    float power_history[POWER_HISTORY_SLOTS] = {0};            // Resistência total (W)
    float pv_history[POWER_HISTORY_SLOTS] = {0};               // PV (W)
    float grid_history[POWER_HISTORY_SLOTS] = {0};             // Rede (W, negativo=exportar)
    float temp_water_history[POWER_HISTORY_SLOTS];             // Temperatura termoacumulador (°C, -1=sem dados)
    // v1.3.0: per-channel power history (W) — chart shows enabled channels separately
    float power_history_ch[4][POWER_HISTORY_SLOTS] = {{0}};
    float channel_power_now[4] = {0};                          // Potência instantânea por canal (W)
    uint8_t power_history_index = 0;
    bool power_history_filled = false;
    uint32_t last_power_record_ms = 0;

    // Detecção de termostato saturado
    bool thermostat_open = false;           // True quando termostato detectado como aberto
    uint32_t thermostat_detect_start_ms = 0; // millis() quando condição começou
    
    // Per-channel current duty (0-255) — updated by load_control task
    uint8_t ch_duty[4] = {0, 0, 0, 0};
    
    SensorData sensors;
    PowerData power;
    
    uint32_t uptime_ms = 0;
    uint32_t last_heartbeat_ms = 0;
    char last_reset_reason[40] = "UNKNOWN";  // Causa do último reset (para diagnóstico)
};

// Estado global singleton
extern SystemState g_system_state;

#endif // SYSTEM_STATE_H
