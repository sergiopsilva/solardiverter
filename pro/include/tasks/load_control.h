#ifndef LOAD_CONTROL_H
#define LOAD_CONTROL_H

#include <Arduino.h>
#include "config.h"
#include "system_state.h"
#include "drivers/pwm_driver.h"

/**
 * @file load_control.h
 * @brief Controlo de carga resistiva baseado em excedente solar
 */

class LoadControl {
    /**
     * Ajusta o PWM rapidamente após fim de schedule (chamado internamente)
     */
    void adjustPwmForAutoMode();
public:
    LoadControl() = default;
    ~LoadControl() = default;
    
    /**
     * Inicializa o controlo de carga
     */
    void init(PWMDriver& pwm, const PWMConfig& config);
    
    /**
     * Calcula excedente solar e ajusta PWM
     * @param solar_production Potência solar gerada (W)
     * @param grid_power Potência da rede (W) - positivo=importa, negativo=exporta
     * @param triac_temp Temperatura atual do Triac
     * @param triac_max_temp Temperatura máxima segura do Triac
     * @param battery_soc SOC da bateria (0-100)
     */
    void update(float solar_production, float grid_power, float triac_temp, float triac_max_temp, float battery_soc);
    
    /**
     * Define o PWM manualmente
     */
    void setPWM(uint8_t duty);

    /**
     * Verifica e aplica agendamentos
     * @param schedules Array de agendamentos (normalmente global)
     * @param timeinfo Hora atual
     * @param temp_sensor_val Temperatura (para controlo termico do agendamento)
     * @return true se um agendamento estiver ativo e a controlar a carga
     */
    bool processSchedules(const ScheduleConfig schedules[4], const struct tm& timeinfo, float temp_sensor_val);
    
    /**
     * Obtém o PWM atual
     */
    uint8_t getPWM() const { return current_duty_; } // Fix: Return cached duty
    
    /**
     * Verifica se existe um agendamento ativo
     */
    bool isScheduleActive() const { return schedule_active_; }

    /**
     * Obtém excedente calculado (W)
     */
    float getExcessPower() const { return excess_power_; }

    /**
     * Force sync internal state (useful after overrides)
     */
    void syncDuty(uint8_t duty);

    /**
     * Apply current_duty_ across all enabled cascade channels (or to channel 0 if cascade off).
     * Centralized helper used in place of pwm_driver_->setDuty(current_duty_) so that
     * multi-channel cascade behavior is honored on every code path.
     */
    void applyDutyAll();

private:
    PWMDriver* pwm_driver_ = nullptr;
    PWMConfig config_;
    uint8_t current_duty_ = 0;
    float excess_power_ = 0.0f;
    float last_excess_power_ = 0.0f;
    uint32_t last_update_ms_ = 0;
    bool thermal_cutoff_active_ = false;
    
    bool schedule_active_ = false;
    bool schedule_heating_ = false;        // True se schedule ativo está a aquecer (duty > 0), false se parado por Tmax
    int8_t schedule_target_channel_ = -1;  // -1 = global/cascade, 0..3 = canal específico (FIX schedule channel_id)
    uint8_t schedule_target_duty_ = 0;     // Duty alvo do schedule activo (0-255)
    
    // Battery priority anti-oscillation
    float battery_power_avg_ = 0.0f;       // Exponential moving average
    uint32_t last_batt_discharge_ms_ = 0;  // Last time battery was discharging
    uint32_t last_pwm_increase_ms_ = 0;    // Last time PWM was increased
    
    // EMA with asymmetric response: fast for discharge, slow for charge
    static constexpr float BATT_AVG_ALPHA_DISCHARGE = 0.7f;  // Fast response to discharge (danger)
    static constexpr float BATT_AVG_ALPHA_CHARGE = 0.2f;     // Slow response to charge (safe)
    static constexpr uint32_t BATT_STABLE_TIME_MS = 5000;    // Wait 5s after discharge stops
    
    // Battery power validity detection
    uint16_t batt_power_zero_count_ = 0;                     // Count consecutive zero readings
    static constexpr uint16_t BATT_POWER_INVALID_THRESHOLD = 30; // After 30 zeros (~30s), assume no battery support
    bool batt_power_valid_ = true;                           // False if inverter doesn't report battery
    
    // Trend analysis for predictive PWM adjustment
    static constexpr uint8_t TREND_HISTORY_SIZE = 6;     // ~6 seconds of history (1 sample/s)
    float solar_history_[TREND_HISTORY_SIZE] = {0};      // Circular buffer for solar power
    float house_history_[TREND_HISTORY_SIZE] = {0};      // Circular buffer for house consumption
    uint8_t history_index_ = 0;                          // Current position in circular buffer
    bool history_filled_ = false;                        // True after buffer is full once
    float solar_trend_ = 0.0f;                           // W/s - positive = increasing
    float house_trend_ = 0.0f;                           // W/s - positive = increasing consumption
    
    // Helper to calculate trend (linear regression slope)
    float calculateTrend(const float* history, uint8_t size) const;
    
    // Slow source damping (for sources like Onofre SSE with ~5s update intervals)
    float last_grid_power_ = 0.0f;             // Track previous grid power reading
    uint8_t stale_reading_count_ = 0;          // Count cycles with same reading
    uint32_t last_data_change_ms_ = 0;         // When grid_power actually changed
    static constexpr uint8_t STALE_THRESHOLD = 10; // After 10 same readings (~1s), assume slow source
    static constexpr uint8_t MAX_SLOW_STEP = 15;   // Max step size for slow sources (was 3, too slow!)
    
    // Data timeout safety (60 seconds without new data = PWM 0)
    static constexpr uint32_t DATA_TIMEOUT_MS = 60000;  // 60 seconds
    bool data_timeout_active_ = false;                   // True when in timeout mode
    bool first_reading_received_ = false;                // True after first valid power reading (prevents timeout during boot)
    
    // ========== PI-LIKE CONTROL IMPROVEMENTS ==========
    // Fixed control loop interval (80ms for consistent, precise control)
    static constexpr uint32_t CONTROL_LOOP_MS = 80;      // Fixed 80ms control loop
    uint32_t last_control_loop_ms_ = 0;                  // Last control loop execution
    
    // EMA filter for grid_power (smooths oscillations)
    float grid_power_filtered_ = 0.0f;                   // Filtered grid power
    static constexpr float GRID_POWER_ALPHA = 0.3f;      // EMA alpha (0.3 = moderate smoothing)
    bool grid_filter_initialized_ = false;               // First reading flag
    
    // Integral accumulator (I-lite) for eliminating residual error
    float integral_accumulator_ = 0.0f;                  // Accumulates small persistent errors
    static constexpr float INTEGRAL_MAX = 30.0f;         // Max accumulator value (prevents windup)
    static constexpr float INTEGRAL_DEADBAND = 20.0f;    // Only accumulate if |error| > this
    static constexpr float INTEGRAL_RATE = 0.5f;         // Accumulation rate per 100ms cycle
    // ========== END PI-LIKE CONTROL ==========
    
    // Minimum temperature floor (set by min_temp_safety, applied to AUTO/MANUAL)
    uint8_t min_temp_floor_ = 0;                         // 0 = no floor active
    
    // Peak Shaving (Max Grid Import Protection) - member variables for cross-function access
    bool peak_shaving_active_ = false;                   // True when grid import exceeds limit
    uint32_t peak_shave_release_time_ = 0;               // When we went below threshold
    uint8_t peak_shave_saved_duty_ = 0;                  // Duty before peak shaving started
    uint8_t peak_shave_recovery_duty_ = 0;               // Target duty during recovery
    bool peak_shave_recovering_ = false;                 // In slow recovery phase
    uint32_t peak_shave_last_recovery_step_ = 0;         // Last recovery step time
    static constexpr uint32_t PEAK_SHAVE_STABILIZE_MS = 5000;      // Wait 5s before starting recovery
    static constexpr uint32_t PEAK_SHAVE_RECOVERY_INTERVAL_MS = 2000; // Increase every 2s during recovery
    
    // Mode change detection
    LoadMode previous_mode_ = LoadMode::OFF;             // Track mode changes
    bool mode_just_changed_ = false;                     // True for one cycle after mode change
    
    // Reset internal state on mode change
    void resetModeState();
};

#endif // LOAD_CONTROL_H
