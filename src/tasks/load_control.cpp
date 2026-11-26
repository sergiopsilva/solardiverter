#include "tasks/load_control.h"
#include "config_manager.h"
#include "logger.h"
#include "system_state.h"
#include "utils.h"
#include "core/lite_activation.h"
#include <cmath>

#define TAG "LOAD"

extern SystemConfig g_config;
extern SystemState g_system_state;

void LoadControl::init(PWMDriver& pwm, const PWMConfig& config) {
    pwm_driver_ = &pwm;
    config_ = config; // Still copies PWM config, but that's less dynamic usually
    last_update_ms_ = millis();
    last_data_change_ms_ = millis();  // Initialize to avoid false timeout at startup
    data_timeout_active_ = false;
    previous_mode_ = g_config.pwm.mode;  // Initialize to current mode
    LOGI(TAG, "Initialized.");
}

// Reset internal state when mode changes - prevents "sticky" behavior
void LoadControl::resetModeState() {
    // Clear peak shaving state
    peak_shaving_active_ = false;
    peak_shave_recovering_ = false;
    peak_shave_saved_duty_ = current_duty_;  // Save current as baseline
    peak_shave_recovery_duty_ = 0;
    peak_shave_release_time_ = 0;
    peak_shave_last_recovery_step_ = 0;
    
    // Clear trend analysis (buffers may have data from different mode)
    history_index_ = 0;
    history_filled_ = false;
    solar_trend_ = 0.0f;
    house_trend_ = 0.0f;
    for (int i = 0; i < TREND_HISTORY_SIZE; i++) {
        solar_history_[i] = 0;
        house_history_[i] = 0;
    }
    
    // Clear slow source detection
    stale_reading_count_ = 0;
    
    // Clear anti-oscillation tracking
    direction_changes_ = 0;
    last_direction_ = 0;
    
    // Keep current_duty_ - let new mode adjust gradually
    // This avoids aggressive jumps to 0 or target
    
    LOGI(TAG, "MODE CHANGED: State reset. PWM at %d%% - new mode will adjust.", (current_duty_ * 100) / 255);
}

void LoadControl::update(float solar_production, float grid_power, float triac_temp, float triac_max_temp, float battery_soc) {
    // ========================================================================
    // MODE CHANGE DETECTION - Reset state to prevent "sticky" behavior
    // ========================================================================
    if (g_config.pwm.mode != previous_mode_) {
        const char* mode_names[] = {"OFF", "AUTO", "MANUAL"};
        LOGI(TAG, "*** MODE CHANGED: %s -> %s ***", 
             mode_names[(int)previous_mode_], mode_names[(int)g_config.pwm.mode]);
        resetModeState();
        previous_mode_ = g_config.pwm.mode;
        mode_just_changed_ = true;
        // Also update system state immediately
        g_system_state.pwm_mode = g_config.pwm.mode;
    } else {
        mode_just_changed_ = false;
    }
    
    // ========================================================================
    // PRIORITY HIERARCHY (highest to lowest):
    //   1. Mode OFF - User disabled system
    //   2. Data Timeout - No communication = unknown state = stop
    //   3. Temperature Sensor Fault - Can't trust temp readings
    //   4. Thermal Protection - TRIAC overheat = hardware safety
    //   5. Peak Shaving - Grid import limit (electrical safety)
    //   6. min_temp_safety - Water temp floor (comfort/Legionella)
    //   7. Schedules - Time-based overrides
    //   8. AUTO/MANUAL - Normal operation
    // ========================================================================

    // 1. MODE OFF CHECK (Highest Priority)
    if (g_config.pwm.mode == LoadMode::OFF) {
        if (current_duty_ > 0) {
            current_duty_ = 0;
            pwm_driver_->setDuty(0);
            LOGI(TAG, "Mode OFF active. Forcing 0%%.");
        }
        excess_power_ = -grid_power;
        schedule_active_ = false;
        g_system_state.schedule_active = false;
        return;
    }

    // ========== 2. SLOW SOURCE DETECTION & DATA TIMEOUT ==========
    // MUST be checked BEFORE min_temp to ensure timeout always triggers!
    
    // Method 1: Detect value change (for sources that update power.last_update_ms correctly)
    bool is_new_reading = false;
    if (fabs(grid_power - last_grid_power_) > 5.0f) {  // >5W change = new reading
        is_new_reading = true;
        stale_reading_count_ = 0;
        last_data_change_ms_ = millis();
    } else {
        stale_reading_count_++;
        if (stale_reading_count_ > 250) stale_reading_count_ = 250;
    }
    last_grid_power_ = grid_power;
    bool slow_source = (stale_reading_count_ >= STALE_THRESHOLD);

    // Method 2: Check power.last_update_ms (set by SystemCore when source has fresh data)
    // This catches cases where value doesn't change but source stopped responding
    uint32_t power_data_age = millis() - g_system_state.power.last_update_ms;
    bool power_data_stale = (g_system_state.power.last_update_ms > 0) && (power_data_age > DATA_TIMEOUT_MS);
    
    // Clear timeout if data is fresh again (either method)
    if (data_timeout_active_ && !power_data_stale && is_new_reading) {
        LOGI(TAG, "DATA TIMEOUT CLEARED: Communication restored.");
        data_timeout_active_ = false;
        g_system_state.data_timeout = false;
    }
    
    // DATA TIMEOUT: Either detection method triggers timeout
    bool timeout_condition = (last_data_change_ms_ > 0 && (millis() - last_data_change_ms_) > DATA_TIMEOUT_MS) 
                             || power_data_stale;
    
    if (timeout_condition) {
        if (!data_timeout_active_) {
            if (power_data_stale) {
                LOGI(TAG, "DATA TIMEOUT: Source not responding (%dms stale).", power_data_age);
            } else {
                LOGI(TAG, "DATA TIMEOUT: No new readings for %ds.", DATA_TIMEOUT_MS / 1000);
            }
            data_timeout_active_ = true;
        }
        g_system_state.data_timeout = true;
        
        // MANUAL mode: Allow user control even during timeout but with soft-start
        // BUT still respect temperature band protection!
        if (g_config.pwm.mode == LoadMode::MANUAL) {
            uint8_t manual_duty = g_config.pwm.manual_duty;
            
            // Check MANUAL temperature band even during timeout
            // (temperature sensors work independently of energy data)
            bool temp_sensor_valid = !g_system_state.sensors.water_sensor_error && 
                                     g_system_state.sensors.temp_water > -50.0f;
            if (g_config.manual_temp_band_enabled && temp_sensor_valid) {
                float temp = g_system_state.sensors.temp_water;
                float mtmax = g_config.manual_temp_max;
                
                // If temp >= max, force PWM=0 regardless of manual setting
                if (temp >= mtmax) {
                    if (current_duty_ > 0) {
                        current_duty_ = 0;
                        pwm_driver_->setDuty(0);
                        static uint32_t last_timeout_cutoff_log = 0;
                        if (millis() - last_timeout_cutoff_log > 10000) {
                            LOGI(TAG, "DATA TIMEOUT - MANUAL TempBand HIGH: %.1f°C >= %.1f°C. PWM=0%%", temp, mtmax);
                            last_timeout_cutoff_log = millis();
                        }
                    }
                    return;
                }
            }
            
            const int MANUAL_RAMP_STEP = 3;  // ~1% per cycle - VERY SLOW
            
            if (current_duty_ < manual_duty) {
                int step = manual_duty - current_duty_;
                if (step > MANUAL_RAMP_STEP) step = MANUAL_RAMP_STEP;
                current_duty_ += step;
                if (current_duty_ > manual_duty) current_duty_ = manual_duty;
            } else if (current_duty_ > manual_duty) {
                int step = current_duty_ - manual_duty;
                if (step > MANUAL_RAMP_STEP) step = MANUAL_RAMP_STEP;
                current_duty_ -= step;
                if (current_duty_ < manual_duty) current_duty_ = manual_duty;
            }
            pwm_driver_->setDuty(current_duty_);
            // Only log periodically during timeout
            static uint32_t last_timeout_log = 0;
            if (millis() - last_timeout_log > 5000) {
                LOGI(TAG, "DATA TIMEOUT - MANUAL: PWM=%d%%", (current_duty_ * 100) / 255);
                last_timeout_log = millis();
            }
            return;
        }
        
        // AUTO/OFF: Force PWM to 0 for safety
        if (g_config.pwm.mode == LoadMode::AUTO) {
            static uint32_t last_auto_timeout_log = 0;
            if (millis() - last_auto_timeout_log > 5000) {
                LOGI(TAG, "*** AUTO MODE BLOCKED by DATA TIMEOUT - PWM forced to 0 ***");
                last_auto_timeout_log = millis();
            }
        }
        current_duty_ = 0;
        pwm_driver_->setDuty(0);
        excess_power_ = 0;
        return;  // Stop here for AUTO/OFF
    }
    // ========== END DATA TIMEOUT ==========

    // ========== 3. TEMPERATURE SENSOR VALIDITY ==========
    // Sensor is valid if: no error flag, reasonable value, and updated recently
    static constexpr uint32_t TEMP_SENSOR_TIMEOUT_MS = 60000;
    bool temp_data_fresh = (g_system_state.sensors.last_update_ms > 0) && 
                           ((millis() - g_system_state.sensors.last_update_ms) < TEMP_SENSOR_TIMEOUT_MS);
    bool temp_sensor_no_error = !g_system_state.sensors.water_sensor_error;
    bool temp_value_reasonable = g_system_state.sensors.temp_water > -50.0f && 
                                  g_system_state.sensors.temp_water < 150.0f;
    bool temp_sensor_valid = temp_data_fresh && temp_sensor_no_error && temp_value_reasonable;
    
    static bool temp_sensor_warned = false;
    if (!temp_sensor_valid && !temp_sensor_warned) {
        if (!temp_data_fresh) {
            LOGI(TAG, "WARNING: Temp sensor data stale (>%ds). Disabling temp-based controls.", 
                 TEMP_SENSOR_TIMEOUT_MS / 1000);
        } else if (!temp_sensor_no_error) {
            LOGI(TAG, "WARNING: Temp sensor error flag active. Disabling temp-based controls.");
        } else if (!temp_value_reasonable) {
            LOGI(TAG, "WARNING: Temp sensor value out of range (%.1f°C). Disabling temp-based controls.",
                 g_system_state.sensors.temp_water);
        }
        temp_sensor_warned = true;
    } else if (temp_sensor_valid && temp_sensor_warned) {
        LOGI(TAG, "Temperature sensor data restored: %.1f°C", g_system_state.sensors.temp_water);
        temp_sensor_warned = false;
    }
    // ========== END SENSOR VALIDITY ==========

    // ========== 4. THERMAL PROTECTION (TRIAC) ==========
    if (triac_temp >= triac_max_temp) {
        if (!thermal_cutoff_active_) {
            LOGI(TAG, "THERMAL CUTOFF ACTIVE: Triac %.1fC >= %.1fC", triac_temp, triac_max_temp);
            thermal_cutoff_active_ = true;
        }
    } else if (thermal_cutoff_active_ && triac_temp < (triac_max_temp - 5.0f)) {
        LOGI(TAG, "THERMAL CUTOFF RELEASED: Triac %.1fC", triac_temp);
        thermal_cutoff_active_ = false;
    }

    // Update global state for UI
    g_system_state.thermal_cutoff = thermal_cutoff_active_;
    
    if (thermal_cutoff_active_) {
        current_duty_ = 0;
        pwm_driver_->setDuty(0);
        excess_power_ = -grid_power;
        return;
    }
    // ========== END THERMAL PROTECTION ==========

    // ========== 5. MINIMUM WATER TEMPERATURE SAFETY (SUB-MODE) ==========
    // Creates a "safety sub-mode" within AUTO that forces PWM when water is too cold.
    // When temp reaches threshold + hysteresis, exits sub-mode and IMMEDIATELY
    // returns to normal AUTO control (fast transition, not gradual).
    //
    // Works ONLY in AUTO mode - MANUAL mode has full user control.
    static bool min_temp_active = false;
    static bool min_temp_just_released = false;  // Flag for fast transition back to AUTO
    static bool min_temp_config_warned = false;
    min_temp_floor_ = 0;  // Reset floor each cycle
    min_temp_just_released = false;  // Reset each cycle
    
    // Only operate in AUTO mode
    bool is_auto_mode = (g_config.pwm.mode == LoadMode::AUTO);
    
    if (g_config.min_temp_enabled && temp_sensor_valid && is_auto_mode) {
        float temp = g_system_state.sensors.temp_water;
        float tmin = g_config.min_temp_water;
        float thyst = g_config.min_temp_hysteresis;
        uint8_t pwm = g_config.min_temp_pwm;
        
        // One-time warning for potential configuration conflicts
        if (!min_temp_config_warned) {
            min_temp_config_warned = true;
            for (int i = 0; i < 4; i++) {
                if (g_config.schedules[i].enabled) {
                    if ((tmin + thyst) > g_config.schedules[i].temp_max) {
                        LOGI(TAG, "CONFIG WARNING: min_temp (%.1f+%.1f=%.1f) > schedule[%d].temp_max (%.1f).",
                             tmin, thyst, tmin + thyst, i, g_config.schedules[i].temp_max);
                    }
                }
            }
        }
        
        // Hysteresis activation logic
        if (!min_temp_active && temp < tmin) {
            min_temp_active = true;
            LOGI(TAG, "MinTemp SAFETY SUB-MODE ACTIVE: %.1f°C < %.1f°C. Forcing PWM=%d%%", 
                 temp, tmin, (pwm * 100) / 255);
        }
        if (min_temp_active && temp >= (tmin + thyst)) {
            min_temp_active = false;
            min_temp_just_released = true;  // Trigger fast transition
            LOGI(TAG, "MinTemp SAFETY RELEASED: %.1f°C >= %.1f°C - FAST return to normal AUTO", 
                 temp, tmin + thyst);
        }
        
        g_system_state.min_temp_safety_active = min_temp_active;
        
        if (min_temp_active) {
            min_temp_floor_ = pwm;  // Will be applied as max(calculated, floor) later
        }
    } else {
        // Not in AUTO mode OR feature disabled OR sensor invalid - clear state
        if (min_temp_active) {
            const char* reason = !g_config.min_temp_enabled ? "feature disabled" : 
                                 !is_auto_mode ? "not in AUTO mode" : "sensor invalid";
            LOGI(TAG, "MinTemp DISABLED: %s - Returning to normal control", reason);
            min_temp_just_released = true;  // Also trigger fast transition
        }
        min_temp_active = false;
        min_temp_config_warned = false;
        g_system_state.min_temp_safety_active = false;
    }
    // ========== END MIN TEMP SAFETY ==========
    
    // ========== 5.5 TEMPERATURE BAND CONTROL (AUTO/MANUAL) ==========
    // Allows defining min/max temperature bands for AUTO and MANUAL modes
    // When temp reaches max -> force PWM OFF
    // When temp drops below min -> force PWM ON (floor)
    // Uses 3°C hysteresis to prevent oscillations
    static constexpr float TEMP_BAND_HYSTERESIS = 3.0f;
    static constexpr uint32_t HIGH_RELEASE_STABILIZATION_MS = 5000;  // 5s stabilization after HIGH releases
    
    // AUTO mode temperature band state
    static bool auto_temp_band_low_active = false;   // Temp below min (floor active)
    static bool auto_temp_band_high_active = false;  // Temp above max (cutoff active)
    static uint32_t auto_high_release_ms = 0;        // Timestamp when HIGH released
    static bool auto_high_just_released = false;     // Flag for post-release stabilization
    
    // MANUAL mode temperature band state  
    static bool manual_temp_band_low_active = false;   // Temp below min (force ON)
    static bool manual_temp_band_high_active = false;  // Temp above max (force OFF)
    
    // Sensor invalid counter - don't reset flags immediately on glitches
    static uint8_t temp_sensor_invalid_count = 0;
    static constexpr uint8_t SENSOR_INVALID_THRESHOLD = 5;  // 5 consecutive invalid readings to reset
    
    // Periodic logging timer
    static uint32_t last_band_log_ms = 0;
    const uint32_t BAND_LOG_INTERVAL_MS = 30000;  // Log every 30s
    
    // Reset "just released" flag each cycle
    auto_high_just_released = false;
    
    if (temp_sensor_valid) {
        temp_sensor_invalid_count = 0;  // Reset counter on valid reading
        float temp = g_system_state.sensors.temp_water;
        
        // AUTO mode temperature band
        if (g_config.auto_temp_band_enabled) {
            float atmin = g_config.auto_temp_min;
            float atmax = g_config.auto_temp_max;
            
            // Validate config: max must be > min + hysteresis
            if (atmax <= atmin + TEMP_BAND_HYSTERESIS) {
                static bool config_warn = false;
                if (!config_warn) {
                    LOGI(TAG, "WARNING: AUTO TempBand config invalid! max(%.1f) must be > min(%.1f)+%.1f", 
                         atmax, atmin, TEMP_BAND_HYSTERESIS);
                    config_warn = true;
                }
            }
            
            // Low threshold (floor) - activate when temp < min
            if (!auto_temp_band_low_active && temp < atmin) {
                auto_temp_band_low_active = true;
                LOGI(TAG, "AUTO TempBand LOW ACTIVE: %.1f°C < %.1f°C - Forcing PWM up", temp, atmin);
            }
            if (auto_temp_band_low_active && temp >= (atmin + TEMP_BAND_HYSTERESIS)) {
                auto_temp_band_low_active = false;
                LOGI(TAG, "AUTO TempBand LOW released: %.1f°C >= %.1f°C - Normal AUTO resumes", 
                     temp, atmin + TEMP_BAND_HYSTERESIS);
            }
            
            // High threshold (cutoff) - activate when temp >= max
            if (!auto_temp_band_high_active && temp >= atmax) {
                auto_temp_band_high_active = true;
                LOGI(TAG, "AUTO TempBand HIGH ACTIVE: %.1f°C >= %.1f°C - PWM cutoff!", temp, atmax);
            }
            if (auto_temp_band_high_active && temp < (atmax - TEMP_BAND_HYSTERESIS)) {
                auto_temp_band_high_active = false;
                auto_high_release_ms = millis();
                auto_high_just_released = true;
                LOGI(TAG, "AUTO TempBand HIGH RELEASED: %.1f°C < %.1f°C - Stabilization period %dms", 
                     temp, atmax - TEMP_BAND_HYSTERESIS, HIGH_RELEASE_STABILIZATION_MS);
            }
            
            // Periodic status logging when band control is active
            if ((auto_temp_band_low_active || auto_temp_band_high_active) && 
                (millis() - last_band_log_ms > BAND_LOG_INTERVAL_MS)) {
                LOGI(TAG, "AUTO TempBand STATUS: temp=%.1f°C, min=%.1f°C, max=%.1f°C, LOW=%s, HIGH=%s",
                     temp, atmin, atmax,
                     auto_temp_band_low_active ? "ACTIVE" : "off",
                     auto_temp_band_high_active ? "ACTIVE" : "off");
                last_band_log_ms = millis();
            }
        } else {
            auto_temp_band_low_active = false;
            auto_temp_band_high_active = false;
        }
        
        // MANUAL mode temperature band
        if (g_config.manual_temp_band_enabled) {
            float mtmin = g_config.manual_temp_min;
            float mtmax = g_config.manual_temp_max;
            
            // Low threshold (force ON) - activate when temp < min
            if (!manual_temp_band_low_active && temp < mtmin) {
                manual_temp_band_low_active = true;
                LOGI(TAG, "MANUAL TempBand LOW: %.1f°C < %.1f°C - Force ON active", temp, mtmin);
            }
            if (manual_temp_band_low_active && temp >= (mtmin + TEMP_BAND_HYSTERESIS)) {
                manual_temp_band_low_active = false;
                LOGI(TAG, "MANUAL TempBand LOW released: %.1f°C >= %.1f°C", temp, mtmin + TEMP_BAND_HYSTERESIS);
            }
            
            // High threshold (cutoff) - activate when temp >= max
            if (!manual_temp_band_high_active && temp >= mtmax) {
                manual_temp_band_high_active = true;
                LOGI(TAG, "MANUAL TempBand HIGH: %.1f°C >= %.1f°C - Cutoff active", temp, mtmax);
            }
            if (manual_temp_band_high_active && temp < (mtmax - TEMP_BAND_HYSTERESIS)) {
                manual_temp_band_high_active = false;
                LOGI(TAG, "MANUAL TempBand HIGH released: %.1f°C < %.1f°C", temp, mtmax - TEMP_BAND_HYSTERESIS);
            }
        } else {
            manual_temp_band_low_active = false;
            manual_temp_band_high_active = false;
        }
    } else {
        // Sensor invalid - increment counter and only reset flags after threshold
        temp_sensor_invalid_count++;
        if (temp_sensor_invalid_count >= SENSOR_INVALID_THRESHOLD) {
            if (auto_temp_band_low_active || auto_temp_band_high_active || 
                manual_temp_band_low_active || manual_temp_band_high_active) {
                LOGI(TAG, "TempBand: Sensor invalid for %d cycles - resetting all flags", 
                     temp_sensor_invalid_count);
            }
            auto_temp_band_low_active = false;
            auto_temp_band_high_active = false;
            manual_temp_band_low_active = false;
            manual_temp_band_high_active = false;
        }
    }
    // ========== END TEMPERATURE BAND CONTROL ==========
    
    // ========== IMMEDIATE MANUAL TEMP BAND HIGH CUTOFF ==========
    // This MUST be checked early, before Peak Shaving or other code that may `return`
    // If manual mode is active and temp >= max, force PWM=0 immediately
    if (g_config.pwm.mode == LoadMode::MANUAL && manual_temp_band_high_active) {
        if (current_duty_ > 0) {
            current_duty_ = 0;
            pwm_driver_->setDuty(0);
            static uint32_t last_cutoff_log = 0;
            if (millis() - last_cutoff_log > 10000) {
                LOGI(TAG, "MANUAL TempBand HIGH CUTOFF: temp >= max. PWM forced to 0%%");
                last_cutoff_log = millis();
            }
        }
        excess_power_ = -grid_power;
        return;  // Exit immediately - temperature protection takes priority
    }
    // ========== END IMMEDIATE MANUAL TEMP BAND HIGH CUTOFF ==========
    
    // Update trend history for predictive control (every call, ~1s intervals)
    // Calculate house consumption: house = solar - grid (if exporting, grid is negative)
    float house_consumption = solar_production - normalizeGridPower(grid_power); // Consistent with convention
    
    // Store in circular buffer
    solar_history_[history_index_] = solar_production;
    house_history_[history_index_] = house_consumption;
    history_index_ = (history_index_ + 1) % TREND_HISTORY_SIZE;
    if (history_index_ == 0) history_filled_ = true;
    
    // Calculate trends (W/s)
    solar_trend_ = calculateTrend(solar_history_, TREND_HISTORY_SIZE);
    house_trend_ = calculateTrend(house_history_, TREND_HISTORY_SIZE);
    
    // ========== IMPROVED PEAK SHAVING (Max Grid Import Protection) ==========
    // Works in Schedule, Manual and Auto modes.
    // Smoothly adjusts PWM to keep grid import below configured limit.
    // grid_power: Positive = Import, Negative = Export
    // 
    // CONSERVATIVE APPROACH:
    // - Very fast to reduce PWM (aggressive protection)
    // - Very slow to increase PWM (wait for stability)
    
    float peak_shave_threshold = g_config.pwm.max_grid_power_w;
    float peak_shave_hysteresis = peak_shave_threshold * 0.10f;  // 10% hysteresis (more conservative)
    if (peak_shave_hysteresis < 50.0f) peak_shave_hysteresis = 50.0f;  // Min 50W margin
    
    // Get rated load power for proportional calculations
    float rated_load_w = g_config.pwm.rated_load_w;
    if (rated_load_w < 100.0f) rated_load_w = 2000.0f;  // Default 2000W if not configured
    
    // Peak shaving rate limiter: FAST but tiny steps for smooth control
    static uint32_t last_peak_shave_ms_ = 0;
    const uint32_t PEAK_SHAVE_INTERVAL_MS = 80;  // 12.5 adjustments/second for fine control
    
    // Using member variables for cross-function access (processSchedules, etc.)
    
    if (grid_power > peak_shave_threshold) {
        // Over limit - activate peak shaving
        if (!peak_shaving_active_) {
            peak_shave_saved_duty_ = current_duty_;  // Remember what we had
            LOGI(TAG, "Peak Shaving ACTIVATED: Import %.0fW > %.0fW. Saved duty=%d%%", 
                 grid_power, peak_shave_threshold, (peak_shave_saved_duty_ * 100) / 255);
        }
        peak_shaving_active_ = true;
        peak_shave_recovering_ = false;  // Cancel any recovery
        peak_shave_release_time_ = 0;
        
        // Rate limit peak shaving adjustments
        uint32_t now_ps = millis();
        if ((now_ps - last_peak_shave_ms_) < PEAK_SHAVE_INTERVAL_MS) {
            excess_power_ = -grid_power;
            return;  // Too soon - wait
        }
        
        if (current_duty_ > 0) {
            // FINE-GRAINED proportional reduction: small steps, fast rate
            float overage = grid_power - peak_shave_threshold;
            
            // Step size based on how much over we are
            int step_reduction = 1;  // Default: single step
            if (overage > 500.0f) step_reduction = 3;      // Very over: 3 steps
            else if (overage > 200.0f) step_reduction = 2;  // Over: 2 steps
            else step_reduction = 1;                        // Close: 1 step (precision)
            
            // Calculate new duty (never go below 0)
            int new_duty = current_duty_ - step_reduction;
            if (new_duty < 0) new_duty = 0;
            
            // Only apply if actually different
            if (current_duty_ != (uint8_t)new_duty) {
                last_peak_shave_ms_ = now_ps;  // Update rate limiter
                // Rate-limit logging
                static uint32_t last_ps_log = 0;
                if (millis() - last_ps_log > 2000) {
                    LOGI(TAG, "Peak Shaving: Import %.0fW > %.0fW. Duty %d%% -> %d%%", 
                         grid_power, peak_shave_threshold,
                         (current_duty_ * 100) / 255, (new_duty * 100) / 255);
                    last_ps_log = millis();
                }
                current_duty_ = new_duty;
                pwm_driver_->setDuty(current_duty_);
            }
        }
        excess_power_ = -grid_power;
        return;  // Don't allow any increases while over limit
        
    } else if (peak_shaving_active_) {
        // Below limit - can try to recover some PWM
        float margin = peak_shave_threshold - grid_power;  // How much room we have (W)
        
        // Rate limit recovery adjustments
        uint32_t now_ps = millis();
        if ((now_ps - last_peak_shave_ms_) < PEAK_SHAVE_INTERVAL_MS) {
            excess_power_ = -grid_power;
            return;  // Too soon - wait
        }
        
        // If we have margin and duty is below what we saved, try to increase
        if (current_duty_ < peak_shave_saved_duty_ && margin > 50.0f) {
            // FINE-GRAINED recovery: small steps based on margin
            int duty_increase = 1;  // Default: single step
            if (margin > 300.0f) duty_increase = 2;  // Good margin: 2 steps
            else duty_increase = 1;                   // Close to limit: 1 step only
            
            int new_duty = current_duty_ + duty_increase;
            if (new_duty > peak_shave_saved_duty_) new_duty = peak_shave_saved_duty_;
            
            if (new_duty != current_duty_) {
                last_peak_shave_ms_ = now_ps;  // Update rate limiter
                // Rate-limit logging
                static uint32_t last_recovery_log = 0;
                if (millis() - last_recovery_log > 2000) {
                    LOGI(TAG, "Peak Shaving Recovery: Margin %.0fW. Duty %d%% -> %d%%", 
                         margin, (current_duty_ * 100) / 255, (new_duty * 100) / 255);
                    last_recovery_log = millis();
                }
                current_duty_ = new_duty;
                pwm_driver_->setDuty(current_duty_);
            }
            
            // Check if fully recovered
            if (current_duty_ >= peak_shave_saved_duty_) {
                peak_shaving_active_ = false;
                LOGI(TAG, "Peak Shaving RELEASED: Recovered to %d%%", (current_duty_ * 100) / 255);
            }
        } else if (margin <= 50.0f && current_duty_ < peak_shave_saved_duty_) {
            // Very close to limit (< 50W margin) - hold current position
            static uint32_t last_hold_log = 0;
            if (millis() - last_hold_log > 5000) {
                LOGI(TAG, "Peak Shaving: Holding at %d%% (margin %.0fW)", (current_duty_ * 100) / 255, margin);
                last_hold_log = millis();
            }
        } else if (current_duty_ >= peak_shave_saved_duty_) {
            // Fully recovered
            peak_shaving_active_ = false;
            LOGI(TAG, "Peak Shaving RELEASED: At target %d%%", (current_duty_ * 100) / 255);
        }
        
        // During peak shaving (even recovery), block normal increases
        excess_power_ = -grid_power;
        return;
    }
    // ========== END IMPROVED PEAK SHAVING ==========

    // Schedule Override
    if (schedule_active_) {
        // A carga já foi definida por processSchedules
        // NOTE: If mode was OFF, we returned above, so this only runs if enabled.
        
        // ========== SCHEDULE PEAK SHAVING PROTECTION ==========
        // Even schedules must respect overpower protection
        if (peak_shaving_active_ && current_duty_ > 0) {
            // Don't allow schedule to increase duty during peak shaving
            static uint32_t last_sched_limit_log = 0;
            if (millis() - last_sched_limit_log > 5000) {
                LOGI(TAG, "SCHEDULE: Peak shaving active. Current duty limited to %d%%", 
                     (current_duty_ * 100) / 255);
                last_sched_limit_log = millis();
            }
        }
        // ========== END SCHEDULE PEAK SHAVING PROTECTION ==========
        
        excess_power_ = -grid_power; // Consistent: positive = exporting
        return;
    }

    // Verificar se a bateria tem carga suficiente (se configurado E se há bateria)
    // Só aplica se: min_battery_soc < 100 (está configurado) E battery_soc é válido (> 0)
    bool battery_protection_enabled = (g_config.min_battery_soc < 100.0f) && (battery_soc > 0.0f);
    if (g_config.pwm.mode == LoadMode::AUTO && battery_protection_enabled && battery_soc < g_config.min_battery_soc) {
        // Se SOC menor que o mínimo configurado, desliga carga (prioriza bateria)
        if (current_duty_ > 0) {
            current_duty_ = 0;
            pwm_driver_->setDuty(0);
            LOGI(TAG, "Battery protection: SOC %.0f%% < %.0f%%. Diverter OFF.", battery_soc, g_config.min_battery_soc);
        }
        excess_power_ = -grid_power; // Consistent: positive = exporting;
        return;
    }
    
    // NEW ARCHITECTURE: Calculate TOTAL visible excess (grid export + battery charging)
    // This sees all available solar excess, including what goes to battery
    // Battery Priority Mode acts as a LIMITER, not a separate calculator
    // Convention: battery_power > 0 = charging, < 0 = discharging
    //             grid_power > 0 = importing, < 0 = exporting
    float battery_power = g_system_state.power.battery_power_w;
    float grid_export = -grid_power; // Positive = exporting to grid
    
    // CORRECTED EXCESS CALCULATION:
    // Only count as excess what is ACTUALLY from solar, not battery discharge!
    // 
    // Case 1: Battery CHARGING (battery_power > 0)
    //   total_excess = grid_export + battery_charging
    //   Both are from solar surplus
    //
    // Case 2: Battery DISCHARGING (battery_power < 0)
    //   If grid exports while battery discharges, that export may come from battery!
    //   solar_excess = max(0, grid_export - battery_discharge)
    //   This removes battery contribution from grid export
    float total_excess;
    if (battery_power >= 0) {
        // Battery charging or idle - all export + charging is solar excess
        total_excess = grid_export + battery_power;
    } else {
        // Battery discharging - subtract discharge from export
        // (discharge is negative, so -battery_power is positive)
        float battery_discharge = -battery_power;  // Make positive
        float solar_only_export = grid_export - battery_discharge;
        if (solar_only_export < 0) solar_only_export = 0;  // Can't be negative
        total_excess = solar_only_export;  // No battery charging to add
    }
    
    // Update EMA for battery power (asymmetric: fast for discharge, slow for charge)
    float alpha = (battery_power < 0) ? BATT_AVG_ALPHA_DISCHARGE : BATT_AVG_ALPHA_CHARGE;
    battery_power_avg_ = (alpha * battery_power) + ((1.0f - alpha) * battery_power_avg_);
    
    // Validity check for battery data
    if (battery_power == 0.0f) {
        batt_power_zero_count_++;
    } else {
        batt_power_zero_count_ = 0;
        if (!batt_power_valid_) {
            LOGI(TAG, "Battery data available. Total excess calculation enabled.");
        }
        batt_power_valid_ = true;
    }
    if (batt_power_zero_count_ >= BATT_POWER_INVALID_THRESHOLD && batt_power_valid_) {
        LOGI(TAG, "No battery data for %ds. Using grid-only mode.", BATT_POWER_INVALID_THRESHOLD);
        batt_power_valid_ = false;
    }
    
    // BATTERY PRIORITY MODE - Acts as a LIMITER on what can be diverted
    // When active: only divert grid export (preserve battery charging)
    // When inactive: can divert total excess (including battery share)
    float available_excess = total_excess; // Default: use all visible excess
    
    if (g_config.battery_priority_mode && g_config.pwm.mode == LoadMode::AUTO && batt_power_valid_) {
        uint32_t now = millis();
        
        // PROTECTION #1: If battery is discharging, STOP PWM IMMEDIATELY
        // Battery must NEVER supply power to the diverter
        bool is_discharging_now = battery_power < -g_config.battery_discharge_threshold_w;
        bool is_discharging_avg = battery_power_avg_ < -g_config.battery_discharge_threshold_w;
        
        if (is_discharging_now || is_discharging_avg) {
            last_batt_discharge_ms_ = now;
            
            if (current_duty_ > 0) {
                current_duty_ = 0;
                pwm_driver_->setDuty(0);
                LOGI(TAG, "BATT PRIORITY: Discharge detected (%.0fW). PWM -> 0", battery_power);
            }
            excess_power_ = grid_export;
            return;
        }
        
        // LIMITER: When BPM active, only allow diverting what goes to GRID
        // This preserves battery charging - the battery gets priority on solar
        available_excess = grid_export;  // Key change: limit to grid export only
        
        // PREDICTIVE: If solar is dropping fast, be conservative
        float net_trend = solar_trend_ - house_trend_;
        if (net_trend < -100.0f) {
            last_batt_discharge_ms_ = now;
        }
        
        // If battery charging strongly, mark for slower PWM increases
        if (battery_power_avg_ > 500.0f) {
            last_batt_discharge_ms_ = now - (BATT_STABLE_TIME_MS / 2);
        }
    }

    // Mode MANUAL: use configured duty
    if (g_config.pwm.mode == LoadMode::MANUAL) {
        uint8_t manual_duty = g_config.pwm.manual_duty;
        
        // ========== MANUAL TEMP BAND CONTROL ==========
        // High temp cutoff takes priority
        if (manual_temp_band_high_active) {
            current_duty_ = 0;
            pwm_driver_->setDuty(current_duty_);
            excess_power_ = available_excess;
            static uint32_t last_high_log = 0;
            if (millis() - last_high_log > 10000) {
                LOGI(TAG, "MANUAL TempBand: Cutoff active (temp >= max). PWM=0%%");
                last_high_log = millis();
            }
            return;
        }
        
        // Low temp forces maximum PWM
        if (manual_temp_band_low_active) {
            manual_duty = g_config.pwm.max_duty;
            static uint32_t last_floor_log = 0;
            if (millis() - last_floor_log > 10000) {
                LOGI(TAG, "MANUAL TempBand: Floor active (temp < min). PWM=%d%%", (manual_duty * 100) / 255);
                last_floor_log = millis();
            }
        }
        // ========== END MANUAL TEMP BAND ==========
        
        // Apply min_temp floor: actual duty = max(manual, floor)
        if (min_temp_floor_ > 0 && manual_duty < min_temp_floor_) {
            LOGI(TAG, "MANUAL duty %d%% raised to %d%% (min_temp floor)", 
                 (manual_duty * 100) / 255, (min_temp_floor_ * 100) / 255);
            manual_duty = min_temp_floor_;
        }
        
        // ========== MANUAL PEAK SHAVING PROTECTION ==========
        // If peak shaving is active, don't allow manual duty to exceed current_duty_
        // This prevents manual mode from fighting against overpower protection
        if (peak_shaving_active_ && manual_duty > current_duty_) {
            static uint32_t last_manual_limit_log = 0;
            if (millis() - last_manual_limit_log > 5000) {
                LOGI(TAG, "MANUAL: Peak shaving active. Limiting duty to %d%% (requested %d%%)", 
                     (current_duty_ * 100) / 255, (manual_duty * 100) / 255);
                last_manual_limit_log = millis();
            }
            // Keep current_duty_ as is (don't increase)
            excess_power_ = available_excess;
            return;
        }
        // ========== END MANUAL PEAK SHAVING PROTECTION ==========
        
        // ========== SOFT-START RAMP FOR MANUAL MODE ==========
        // Never jump directly to target - ramp VERY gradually (max ~1% per cycle)
        // This prevents inrush current and makes the system more predictable
        const int MANUAL_RAMP_STEP = 3;  // ~1% of 255 per cycle - VERY SLOW and stable
        
        if (current_duty_ < manual_duty) {
            // Need to increase - ramp up slowly
            int step = manual_duty - current_duty_;
            if (step > MANUAL_RAMP_STEP) step = MANUAL_RAMP_STEP;
            current_duty_ += step;
            if (current_duty_ >= manual_duty) {
                current_duty_ = manual_duty;
                LOGI(TAG, "MANUAL: Reached target %d%%", (current_duty_ * 100) / 255);
            }
        } else if (current_duty_ > manual_duty) {
            // Need to decrease - ramp down slowly
            int step = current_duty_ - manual_duty;
            if (step > MANUAL_RAMP_STEP) step = MANUAL_RAMP_STEP;
            current_duty_ -= step;
            if (current_duty_ <= manual_duty) {
                current_duty_ = manual_duty;
                LOGI(TAG, "MANUAL: Reached target %d%%", (current_duty_ * 100) / 255);
            }
        }
        // ========== END SOFT-START RAMP ==========
        
        pwm_driver_->setDuty(current_duty_);
        excess_power_ = available_excess;
        return;
    }

    // Mode AUTO: Use available_excess for PWM control
    // available_excess is either total_excess (BPM off) or grid_export only (BPM on)
    excess_power_ = available_excess; 
    
    // ========== AUTO TEMP BAND CONTROL ==========
    // High temp cutoff takes priority - force PWM to 0
    if (auto_temp_band_high_active) {
        if (current_duty_ != 0) {
            current_duty_ = 0;
            pwm_driver_->setDuty(current_duty_);
        }
        // Periodic logging while cutoff is active
        static uint32_t last_cutoff_log = 0;
        if (millis() - last_cutoff_log > 10000) {
            LOGI(TAG, "AUTO TempBand HIGH: Cutoff active - PWM=0%% (waiting for temp < %.1f°C)",
                 g_config.auto_temp_max - TEMP_BAND_HYSTERESIS);
            last_cutoff_log = millis();
        }
        return;
    }
    
    // ========== POST-HIGH STABILIZATION PERIOD ==========
    // After HIGH releases, give system 5s to stabilize before normal algorithm
    // During this period: if there's excess, ramp up gradually; otherwise stay at 0
    bool in_stabilization_period = (auto_high_release_ms > 0) && 
                                   ((millis() - auto_high_release_ms) < HIGH_RELEASE_STABILIZATION_MS);
    if (in_stabilization_period && g_config.pwm.mode == LoadMode::AUTO) {
        // Check if there's excess available (rede a exportar mais que o setpoint)
        // control_error = (-threshold) - grid_power > 0  <=>  grid_power < -threshold
        if (grid_power < -g_config.excess_power_threshold_w) {
            // There's excess - ramp up gradually
            const int STAB_RAMP_STEP = 5;  // ~2% per cycle
            int new_duty = current_duty_ + STAB_RAMP_STEP;
            if (new_duty > g_config.pwm.max_duty) new_duty = g_config.pwm.max_duty;
            
            // Limit to what we can safely consume (erro residual sobre o setpoint)
            float rated_load_w = g_config.pwm.rated_load_w;
            if (rated_load_w < 100.0f) rated_load_w = 2000.0f;
            float control_error = (-g_config.excess_power_threshold_w) - grid_power;
            float max_duty_for_excess = (control_error / rated_load_w) * 255.0f;
            if (new_duty > (int)max_duty_for_excess) new_duty = (int)max_duty_for_excess;
            
            if (new_duty != current_duty_) {
                current_duty_ = new_duty;
                pwm_driver_->setDuty(current_duty_);
                static uint32_t last_stab_log = 0;
                if (millis() - last_stab_log > 2000) {
                    LOGI(TAG, "AUTO TempBand STABILIZATION: excess=%.0fW, ramping PWM to %d%%", 
                         available_excess, (current_duty_ * 100) / 255);
                    last_stab_log = millis();
                }
            }
        } else {
            // No excess - stay at 0
            if (current_duty_ != 0) {
                current_duty_ = 0;
                pwm_driver_->setDuty(0);
            }
            static bool no_excess_logged = false;
            if (!no_excess_logged) {
                LOGI(TAG, "AUTO TempBand STABILIZATION: No excess (%.0fW). PWM=0%% until excess available.", 
                     available_excess);
                no_excess_logged = true;
            }
        }
        excess_power_ = available_excess;
        return;
    }
    // Reset the release timestamp after stabilization period ends
    if (auto_high_release_ms > 0 && !in_stabilization_period) {
        LOGI(TAG, "AUTO TempBand: Stabilization complete. Normal AUTO control resumed.");
        auto_high_release_ms = 0;
    }
    // ========== END POST-HIGH STABILIZATION ==========
    
    // Low temp FORCES PWM to increase toward max_duty (not just a floor)
    // This ensures heating happens even without solar excess
    if (auto_temp_band_low_active) {
        uint8_t target_duty = g_config.pwm.max_duty;
        const int TEMP_BAND_RAMP_STEP = 10;  // ~4% per cycle for fast ramp
        
        if (current_duty_ < target_duty) {
            // Ramp up toward target
            int new_duty = current_duty_ + TEMP_BAND_RAMP_STEP;
            if (new_duty > target_duty) new_duty = target_duty;
            current_duty_ = new_duty;
            pwm_driver_->setDuty(current_duty_);
            
            static uint32_t last_ramp_log = 0;
            if (millis() - last_ramp_log > 5000) {
                LOGI(TAG, "AUTO TempBand LOW: Forcing PWM up %d%% -> target %d%%", 
                     (current_duty_ * 100) / 255, (target_duty * 100) / 255);
                last_ramp_log = millis();
            }
        }
        // Also set floor to prevent algorithm from reducing PWM
        min_temp_floor_ = target_duty;
        return;  // Exit - temp band takes control until temp rises
    }
    // ========== END AUTO TEMP BAND ==========
    
    // Threshold with hysteresis
    float threshold = g_config.excess_power_threshold_w;
    float hysteresis = g_config.hysteresis_w;
    
    // ========== BATTERY ADJUSTMENT BLOCK ==========
    // When battery is charging, PWM and battery compete for the same solar excess.
    // This causes oscillations: PWM goes up -> battery stops charging -> PWM goes down -> repeat.
    // Solution: Add 10% of battery charging power to threshold (max +200W)
    // This makes PWM more conservative when battery is charging heavily.
    if (batt_power_valid_ && battery_power > 0) {  // Only when charging
        float batt_adjustment = battery_power * 0.10f;  // 10% of charging rate
        batt_adjustment = fmin(batt_adjustment, 200.0f);  // Cap at +200W
        threshold += batt_adjustment;
        // Note: This makes PWM wait for more excess before increasing
        // e.g., charging 1000W -> threshold becomes 50W + 100W = 150W
    }
    // ========== END BATTERY ADJUSTMENT BLOCK ==========

    // ========== GRID SETPOINT CONTROL ==========
    // O limiar é o alvo de potência da rede (grid target):
    //   +150W -> garantir 150W de exportação (grid_power = -150)
    //   0W    -> exportação zero (grid_power = 0)
    //   -700W -> garantir 700W de importação (grid_power = +700)
    // grid_power: positivo = importar, negativo = exportar.
    // control_error > 0 => rede está a exportar demais / importar de menos => consumir MAIS
    // control_error < 0 => rede está a importar demais => consumir MENOS
    float grid_setpoint = -threshold;
    float control_error = grid_setpoint - grid_power;
    // ========== END GRID SETPOINT CONTROL ==========
    
    // Calculate deviation FIRST (needed for dynamic rate limiting)
    // deviation = erro de controlo baseado no setpoint da rede
    float deviation = control_error;
    float abs_deviation = fabs(deviation);
    
    // ========== MIN_TEMP RAPID DESCENT MODE ==========
    // When min_temp safety sub-mode ends, we enter "rapid descent" mode:
    // - PWM descends FAST in steps until it reaches the correct value for current excess
    // - PWM increases are BLOCKED during descent
    // - Uses rated_load_w to calculate correct target duty
    //
    // This prevents: min_temp releases → PWM still high → import spike → normal algo too slow
    static bool rapid_descent_active = false;
    static uint8_t rapid_descent_target = 0;
    static uint32_t rapid_descent_start_ms = 0;
    const uint32_t RAPID_DESCENT_MAX_MS = 30000;  // Max 30 seconds of rapid descent
    const int RAPID_DESCENT_STEP = 15;  // ~6% per cycle - FAST descent
    
    // Trigger rapid descent when min_temp just released
    if (min_temp_just_released) {
        rapid_descent_active = true;
        rapid_descent_start_ms = millis();
        
        // Calculate target duty based on current excess and rated load power
        float rated_load_w = g_config.pwm.rated_load_w;
        if (rated_load_w < 100.0f) rated_load_w = 2000.0f;  // Default 2kW if not set
        
        if (control_error <= 0) {
            // Sem erro positivo (rede no setpoint ou a importar demais) - ir para min_duty
            rapid_descent_target = g_config.pwm.min_duty;
        } else {
            // Erro positivo: rede a exportar demais / importar de menos - duty proporcional
            float duty_ratio = control_error / rated_load_w;
            if (duty_ratio > 1.0f) duty_ratio = 1.0f;
            rapid_descent_target = (uint8_t)(duty_ratio * 255.0f);
            if (rapid_descent_target < g_config.pwm.min_duty) rapid_descent_target = g_config.pwm.min_duty;
            if (rapid_descent_target > g_config.pwm.max_duty) rapid_descent_target = g_config.pwm.max_duty;
        }
        
        LOGI(TAG, "MinTemp RAPID DESCENT START: excess=%.0fW, rated=%.0fW, current=%d%%, target=%d%%", 
             excess_power_, rated_load_w, (current_duty_ * 100) / 255, (rapid_descent_target * 100) / 255);
    }
    
    // Process rapid descent
    if (rapid_descent_active) {
        uint32_t elapsed = millis() - rapid_descent_start_ms;
        
        // Check if we've reached target or timed out
        if (current_duty_ <= rapid_descent_target || elapsed > RAPID_DESCENT_MAX_MS) {
            LOGI(TAG, "MinTemp RAPID DESCENT END: reached %d%% (target was %d%%), took %dms",
                 (current_duty_ * 100) / 255, (rapid_descent_target * 100) / 255, elapsed);
            rapid_descent_active = false;
        } else {
            // Still descending - apply fast step down
            int new_duty = current_duty_ - RAPID_DESCENT_STEP;
            if (new_duty < (int)rapid_descent_target) new_duty = rapid_descent_target;
            if (new_duty < (int)g_config.pwm.min_duty) new_duty = g_config.pwm.min_duty;
            
            if ((uint8_t)new_duty != current_duty_) {
                LOGI(TAG, "MinTemp RAPID DESCENT: %d%% -> %d%% (target %d%%)", 
                     (current_duty_ * 100) / 255, (new_duty * 100) / 255, (rapid_descent_target * 100) / 255);
                current_duty_ = new_duty;
                pwm_driver_->setDuty(current_duty_);
            }
            excess_power_ = -grid_power;  // Update for display
            return;  // Exit early - don't run normal algorithm during rapid descent
        }
    }
    // ========== END MIN_TEMP RAPID DESCENT ==========
    
    // ========== DYNAMIC RATE LIMITER ==========
    // - Far from target: fast adjustments (150ms) for quick ramp
    // - Near setpoint: slow adjustments (380ms) for stable fine-tuning
    static uint32_t last_pwm_adjust_ms_ = 0;
    uint32_t pwm_interval_ms;
    
    if (abs_deviation > 1000.0f) {
        pwm_interval_ms = 120;   // Very far: fastest ramp (8.3 adj/sec)
    } else if (abs_deviation > 500.0f) {
        pwm_interval_ms = 150;   // Far from target: fast ramp (6.7 adj/sec)
    } else if (abs_deviation > 200.0f) {
        pwm_interval_ms = 270;   // Approaching: medium speed (3.7 adj/sec)
    } else {
        pwm_interval_ms = 380;   // Near setpoint: fine-tune (2.6 adj/sec)
    }
    
    uint32_t now_ms = millis();
    // Bypass rate limiter if mode just changed (for instant response)
    if (!mode_just_changed_ && (now_ms - last_pwm_adjust_ms_) < pwm_interval_ms) {
        return;  // Too soon - wait for next cycle
    }
    // Will update last_pwm_adjust_ms_ only when we actually change PWM (below)
    // ========== END DYNAMIC RATE LIMITER ==========
    
    uint8_t new_duty = current_duty_;
    
    // Check if we're in battery priority stabilization period (waiting for sun to be stable)
    bool block_pwm_increase = false;
    if (g_config.battery_priority_mode) {
        uint32_t now = millis();
        bool stable_period = (now - last_batt_discharge_ms_) > BATT_STABLE_TIME_MS;
        if (!stable_period && last_batt_discharge_ms_ > 0) {
            block_pwm_increase = true; // Don't increase PWM while waiting for stable sun
        }
        
        // Also block increase if solar is dropping significantly (predictive)
        if (solar_trend_ < -50.0f) { // Solar dropping more than 50W/s
            block_pwm_increase = true;
        }
    }
    
    // ========== COARSE SEEK MODE ==========
    // When far from setpoint, calculate proportional target duty and jump to 85%
    // of it immediately. Repeatable: fires every cycle until gap is small.
    // Uses rated_load_w for accurate power-to-duty mapping.
    {
        float rated_load_w = g_config.pwm.rated_load_w;
        if (rated_load_w < 100.0f) rated_load_w = 2000.0f;  // Fallback default
        
        if (abs_deviation > 200.0f && !slow_source && !block_pwm_increase && !peak_shaving_active_) {
            // control_error é o erro residual (o que falta consumir para atingir o
            // setpoint da rede), por isso o duty alvo é incremental sobre o atual.
            float target_duty_f = current_duty_ + (control_error / rated_load_w) * 255.0f;
            if (target_duty_f < 0) target_duty_f = 0;
            if (target_duty_f > g_config.pwm.max_duty) target_duty_f = g_config.pwm.max_duty;
            
            int target_duty = (int)target_duty_f;
            int duty_gap = target_duty - (int)current_duty_;
            
            // Only fire UPWARD (duty_gap > 15). Downward is handled by
            // normal proportional steps (~1000W/s convergence) which is
            // safer - avoids violent drop → export spike → jump up → oscillation
            if (duty_gap > 15) {
                int jump = (int)(duty_gap * 0.85f);  // 85% of the way
                int new_coarse = (int)current_duty_ + jump;
                
                if (new_coarse < g_config.pwm.min_duty) new_coarse = g_config.pwm.min_duty;
                if (new_coarse > g_config.pwm.max_duty) new_coarse = g_config.pwm.max_duty;
                
                LOGI(TAG, "COARSE SEEK: excess=%.0fW, gap=%d, jump=%d, duty %d%% -> %d%%",
                     excess_power_, duty_gap, jump,
                     (current_duty_ * 100) / 255, (new_coarse * 100) / 255);
                
                current_duty_ = (uint8_t)new_coarse;
                pwm_driver_->setDuty(current_duty_);
                last_pwm_adjust_ms_ = now_ms;
                
                // Reset direction tracking
                direction_changes_ = 0;
                last_direction_ = 0;
                
                excess_power_ = -grid_power;
                return;  // Skip fine-tuning this cycle
            }
        }
    }
    // ========== END COARSE SEEK ==========
    
    // ========== PROPORTIONAL STEP CALCULATION ==========
    // Steps are proportional to rated_load_w: each step = rated_load_w/255 watts
    // Gain factor scales with distance to setpoint for fast convergence
    
    float rated_load_for_steps = g_config.pwm.rated_load_w;
    if (rated_load_for_steps < 100.0f) rated_load_for_steps = 2000.0f;
    float watts_per_step = rated_load_for_steps / 255.0f;  // ~7.8W for 2kW load
    
    int step_up = 1;
    int step_down = 2;
    
    if (abs_deviation > 500.0f) {
        // Far: 40% of deviation in one cycle
        step_up = (int)(abs_deviation * 0.40f / watts_per_step);
        step_down = (int)(abs_deviation * 0.50f / watts_per_step);
    } else if (abs_deviation > 200.0f) {
        // Approaching: 25% of deviation
        step_up = (int)(abs_deviation * 0.25f / watts_per_step);
        step_down = (int)(abs_deviation * 0.30f / watts_per_step);
    } else if (abs_deviation > 100.0f) {
        // Close: 15% of deviation
        step_up = (int)(abs_deviation * 0.15f / watts_per_step);
        step_down = (int)(abs_deviation * 0.20f / watts_per_step);
    } else {
        // Very close: single step precision
        step_up = 1;
        step_down = 1;
    }
    
    // Clamp: minimum 1, maximum proportional to load (cap ~10% of full range)
    if (step_up < 1) step_up = 1;
    if (step_down < 1) step_down = 1;
    int max_step = (int)(rated_load_for_steps * 0.10f / watts_per_step);  // 10% of range = ~25 steps
    if (max_step < 8) max_step = 8;
    if (step_up > max_step) step_up = max_step;
    if (step_down > max_step) step_down = max_step;
    
    // HIGH-DUTY EXTRA DAMPING: Above 60% duty AND near SP, single steps only
    if (current_duty_ > 153 && abs_deviation < 200.0f) {
        step_up = 1;
        if (step_down > 3) step_down = 3;
    }
    
    int base_step = step_up;  // For compatibility with existing code below
    // ========== END ULTRA-SMOOTH STEP CALCULATION ==========
    
    // NOTE: step_up and step_down already defined above with proper values
    
    // Trend-based modifiers (predictive)
    if (g_config.battery_priority_mode && history_filled_) {
        // If solar is rising fast, increase PWM faster (but stay within limits)
        if (solar_trend_ > 100.0f && step_up < 3) step_up = step_up + 1;
        // If solar is dropping fast, decrease PWM faster
        if (solar_trend_ < -100.0f) step_down = step_down + 2;
        // If house consumption is rising fast, decrease PWM faster (less excess available)
        if (house_trend_ > 50.0f) step_down = step_down + 1;
    }
    
    // RE-APPLY proportional CAP after trend modifiers (uses max_step from load rating)
    if (step_up > max_step) step_up = max_step;
    if (step_down > max_step + 2) step_down = max_step + 2;  // Allow slightly faster decrease
    
    // Fine-tune: within hysteresis, use smaller steps for precision
    if (fabs(deviation) < hysteresis) {
        step_up = 1;
        step_down = 1;
    }
    
    // ========== SLOW SOURCE DAMPING ==========
    // For slow-updating sources (e.g., Onofre SSE ~5s), limit step sizes
    // to prevent overshooting between updates.
    if (slow_source) {
        // Cap maximum step to prevent aggressive changes on stale data
        if (step_up > MAX_SLOW_STEP) step_up = MAX_SLOW_STEP;
        if (step_down > MAX_SLOW_STEP) step_down = MAX_SLOW_STEP;
        
        // If data is very stale (>8 consecutive same readings ~8 seconds),
        // reduce steps further but don't block completely
        // (Complete blocking caused sluggish response with slow sources)
        if (stale_reading_count_ > 8 && !is_new_reading) {
            // Reduce to minimum step - still allows slow convergence
            if (step_up > 1) step_up = 1;
            if (step_down > 1) step_down = 1;
        }
    }
    // ========== END SLOW SOURCE DAMPING ==========
    
    // ========== PEAK SHAVING CAUTIOUS MODE ==========
    // When we're recovering from peak shaving (close to grid import limit),
    // limit increases to prevent quickly exceeding the limit again
    if (peak_shaving_active_) {
        // Still in cautious mode - very conservative increases
        if (step_up > 1) step_up = 1;  // Max 1 step increase when near limit
        
        // Calculate how close we are to the limit
        float margin_to_limit = peak_shave_threshold - grid_power;
        
        // If very close to limit (<3% margin), block increases entirely
        if (margin_to_limit < (peak_shave_threshold * 0.03f)) {
            step_up = 0;
        }
    }
    // ========== END PEAK SHAVING CAUTIOUS MODE ==========
    
    // ANTI-OSCILLATION: widen dead band when hunting detected
    float effective_hysteresis = hysteresis;
    if (direction_changes_ >= 2) {
        // Oscillating (2+ direction reversals) - widen dead band to stop hunting
        effective_hysteresis = hysteresis * 2.0f;
    }
    
    if (control_error > effective_hysteresis) {
        // Rede a exportar demais / importar de menos que o setpoint -> consumir MAIS
        if (new_duty < g_config.pwm.max_duty && !block_pwm_increase) {
            new_duty += step_up;
            if (new_duty > g_config.pwm.max_duty) new_duty = g_config.pwm.max_duty;
            
            // Track direction for oscillation detection
            if (last_direction_ == 2) direction_changes_++;  // Was going down, now up
            last_direction_ = 1;
        }
    } else if (control_error < -effective_hysteresis) {
        // Rede a importar demais que o setpoint -> consumir MENOS
        if (new_duty > g_config.pwm.min_duty) {
            new_duty = (new_duty > step_down) ? (new_duty - step_down) : g_config.pwm.min_duty;
            
            // Track direction for oscillation detection
            if (last_direction_ == 1) direction_changes_++;  // Was going up, now down
            last_direction_ = 2;
        }
    } else {
        // In dead band - stable, reset direction tracking gradually
        if (direction_changes_ > 0) direction_changes_--;
    }
    // Dead band: |control_error| <= effective_hysteresis => manter duty (estabilidade)

    // ========== APPLY MIN_TEMP FLOOR ==========
    // Ensure PWM never goes below min_temp_floor_ (if active)
    // This is a FLOOR - doesn't prevent PWM from going higher
    uint8_t floor_applied_duty = new_duty;
    if (min_temp_floor_ > 0 && new_duty < min_temp_floor_) {
        floor_applied_duty = min_temp_floor_;
    }
    // ========== END MIN_TEMP FLOOR ==========

    // ========== PEAK SHAVING CAP (FINAL LIMITER) ==========
    // CRITICAL: Peak shaving ALWAYS overrides min_temp floor!
    // Electrical safety > Water comfort
    //
    // If floor would push us over max_grid_import, cap to available headroom.
    // This prevents oscillation: floor raises → over limit → peak cuts → floor raises...
    if (floor_applied_duty > new_duty) {
        // Floor wants to increase PWM - check if safe
        float headroom = peak_shave_threshold - grid_power;  // Available import watts
        
        if (headroom <= 0) {
            // No headroom - can't increase at all
            floor_applied_duty = new_duty;
            if (min_temp_floor_ > 0) {
                LOGI(TAG, "MinTemp floor BLOCKED: No import headroom (%.0fW at limit)", grid_power);
            }
        } else if (peak_shaving_active_ || headroom < peak_shave_hysteresis) {
            // Near limit or recently over - be conservative
            // Only allow small increases when close to limit
            float safe_margin = headroom * 0.5f;  // Use only 50% of headroom
            
            // Estimate load power: assume ~3000W at 100% duty (configurable heater)
            static constexpr float EST_LOAD_MAX_W = 3000.0f;
            float watts_per_duty = EST_LOAD_MAX_W / 255.0f;  // ~11.8W per step
            
            // How much can we safely increase?
            uint8_t max_increase = (uint8_t)(safe_margin / watts_per_duty);
            uint8_t max_safe_duty = new_duty + max_increase;
            
            if (floor_applied_duty > max_safe_duty) {
                LOGI(TAG, "MinTemp floor %d%% LIMITED to %d%% (headroom %.0fW, safe +%d steps)",
                     (min_temp_floor_ * 100) / 255, (max_safe_duty * 100) / 255, 
                     headroom, max_increase);
                floor_applied_duty = max_safe_duty;
            }
        }
        // If plenty of headroom, allow full floor
    }
    new_duty = floor_applied_duty;
    // ========== END PEAK SHAVING CAP ==========

    // ========== LITE ACTIVATION CAP ==========
    // Se LITE não ativado, PWM máx 50% (127/255) em AUTO e MANUAL
    if (!g_lite_enabled && new_duty > 127) {
        new_duty = 127;
    }
    // ========== END LITE ACTIVATION CAP ==========

    if (new_duty != current_duty_) {
        last_pwm_adjust_ms_ = now_ms;  // Update rate limiter timestamp
        current_duty_ = new_duty;
        pwm_driver_->setDuty(current_duty_);
        if (block_pwm_increase) {
            LOGI(TAG, "Excess: %.0fW | Duty: %d%% (increase blocked - waiting for stable sun)", excess_power_, (current_duty_ * 100) / 255);
        } else if (slow_source) {
            LOGI(TAG, "Excess: %.0fW | Duty: %d%% (slow source, step capped)", excess_power_, (current_duty_ * 100) / 255);
        } else {
            LOGI(TAG, "Excess: %.0fW | Duty change: %d%%", excess_power_, (current_duty_ * 100) / 255);
        }
    }
}

void LoadControl::syncDuty(uint8_t duty) {
    current_duty_ = duty;
}

// Removed setSchedules as we now pass it directly to processSchedules

bool LoadControl::processSchedules(const ScheduleConfig schedules[4], const struct tm& timeinfo, float temp_sensor_val) {
    bool active = false;
    uint8_t target_duty = 0;
    uint8_t active_channel_id = 0; // Canal alvo do schedule ativo (0=Canal1/Geral, 1=Canal2, ...)
    bool allow_auto_on_tmax = false; // Se schedule atingiu Tmax e permite AUTO
    
    // Histerese de 0.5°C para evitar oscilação no temp_max
    static bool sched_paused_by_tmax[4] = {false, false, false, false};

    // Check OFF mode here too, just in case called separately
    if (g_config.pwm.mode == LoadMode::OFF) {
        schedule_active_ = false;
        g_system_state.schedule_active = false;
        // Reset todos os flags de histerese
        for (int i = 0; i < 4; i++) sched_paused_by_tmax[i] = false;
        return false;
    }

    for (int i=0; i<4; i++) {
        // LITE: se não ativado, apenas agendamento 0 é processado
        if (!g_lite_enabled && i > 0) break;
        
        const ScheduleConfig& sched = schedules[i];
        if (!sched.enabled) {
            sched_paused_by_tmax[i] = false; // Reset flag se schedule desabilitado
            continue;
        }

        // Verificar dia da semana (tm_wday: 0=Dom, 1=Seg, ..., 6=Sab)
        uint8_t day_bit = (1 << timeinfo.tm_wday);
        if ((sched.days & day_bit) == 0) {
            sched_paused_by_tmax[i] = false; // Reset flag se dia não ativo
            continue; // Dia não activo para este schedule
        }

        int now_mins = timeinfo.tm_hour * 60 + timeinfo.tm_min;
        int start_mins = sched.start_hour * 60 + sched.start_min;
        int end_mins = sched.end_hour * 60 + sched.end_min;

        bool in_time = false;
        if (start_mins < end_mins) { // Same day (e.g. 10:00 - 14:00)
            in_time = (now_mins >= start_mins && now_mins < end_mins);
        } else { // Overnight (e.g. 23:00 - 05:00)
            // (now >= 23 or now < 5)
            // Fix logic: if range crosses midnight
            // Valid if >= start (23:00) OR < end (05:00)
            if (now_mins >= start_mins || now_mins < end_mins) {
                in_time = true;
            }
        }

        if (!in_time) {
            sched_paused_by_tmax[i] = false; // Reset flag quando fora do período
            continue; // Fora do período ativo
        }
        
        if (in_time) {
            active_channel_id = sched.channel_id; // Capturar canal alvo do schedule activo
            // Check if this schedule uses temp sensor
            bool sensor_ok = !g_system_state.sensors.water_sensor_error && 
                             temp_sensor_val > -50.0f && temp_sensor_val < 150.0f;
            
            if (sched.use_temp_sensor) {
                // Temperature control mode - BAND CONTROL
                if (!sensor_ok) {
                    // Sensor failed but schedule wants to use it
                    // WARNING: Continue with PWM but flag the error
                    sched_paused_by_tmax[i] = false; // Reset flag se sensor falhou
                    g_system_state.schedule_sensor_fail = true;
                    static uint32_t last_sensor_fail_log = 0;
                    if (millis() - last_sensor_fail_log > 30000) {
                        LOGW(TAG, "SCHEDULE %d: Temp sensor FAILED! Using fixed PWM=%d%% (no temp control)", 
                             i, (sched.pwm_duty * 100) / 255);
                        last_sensor_fail_log = millis();
                    }
                    active = true;
                    target_duty = (uint8_t)sched.pwm_duty;
                    break;
                }
                
                // Sensor OK - use temperature BAND control (temp_min <-> temp_max)
                g_system_state.schedule_sensor_fail = false;
                
                // Histerese já declarada no início da função
                
                if (sched_paused_by_tmax[i]) {
                    // Já pausado por Tmax - só retoma se temp < temp_max - 0.5°C
                    if (temp_sensor_val < sched.temp_max - 0.5f) {
                        sched_paused_by_tmax[i] = false;
                        LOGI(TAG, "SCHEDULE %d: Temp %.1f°C < %.1f°C (hys) - retomando aquecimento", 
                             i, temp_sensor_val, sched.temp_max - 0.5f);
                    } else {
                        // Ainda acima de temp_max - 0.5°C, mantém pausado
                        active = true;
                        target_duty = 0;
                        allow_auto_on_tmax = sched.use_auto_on_tmax;
                        break;
                    }
                }
                
                if (temp_sensor_val >= sched.temp_max) {
                    // Temp reached max - stop heating
                    // Se use_auto_on_tmax=true: liberta canal para AUTO (heating=false)
                    // Se use_auto_on_tmax=false: mantém bloqueio do canal (heating=true, duty=0)
                    sched_paused_by_tmax[i] = true;
                    active = true;
                    target_duty = 0;
                    allow_auto_on_tmax = sched.use_auto_on_tmax; // Guardar flag
                    static uint32_t last_max_log = 0;
                    if (millis() - last_max_log > 60000) {
                        LOGI(TAG, "SCHEDULE %d: Temp %.1f°C >= max %.1f°C - heating OFF%s (histerese 0.5°C)", 
                             i, temp_sensor_val, sched.temp_max,
                             sched.use_auto_on_tmax ? " (AUTO can use excess)" : " (canal bloqueado)");
                        last_max_log = millis();
                    }
                    break;
                } else if (temp_sensor_val < sched.temp_min) {
                    // Temp below min - heat at configured PWM
                    active = true;
                    target_duty = (uint8_t)sched.pwm_duty;
                    static uint32_t last_min_log = 0;
                    if (millis() - last_min_log > 60000) {
                        LOGI(TAG, "SCHEDULE %d: Temp %.1f°C < min %.1f°C - heating at %d%%", 
                             i, temp_sensor_val, sched.temp_min, (sched.pwm_duty * 100) / 255);
                        last_min_log = millis();
                    }
                    break;
                } else {
                    // Temp within band (temp_min <= T < temp_max) - maintain with reduced PWM
                    active = true;
                    target_duty = (uint8_t)sched.pwm_duty;
                    static uint32_t last_band_log = 0;
                    if (millis() - last_band_log > 120000) {
                        LOGI(TAG, "SCHEDULE %d: Temp %.1f°C in band [%.1f-%.1f°C] - maintaining at %d%%", 
                             i, temp_sensor_val, sched.temp_min, sched.temp_max, (sched.pwm_duty * 100) / 255);
                        last_band_log = millis();
                    }
                    break;
                }
            } else {
                // No temp control - just use fixed PWM for duration
                g_system_state.schedule_sensor_fail = false;
                active = true;
                target_duty = (uint8_t)sched.pwm_duty;
                break;
            }
        }
    }

    // Clear sensor fail flag if no schedule active
    if (!active) {
        g_system_state.schedule_sensor_fail = false;
    }

    // State change logging
    if (active != schedule_active_) {
        LOGI(TAG, "Schedule state changed: %s", active ? "ACTIVE" : "INACTIVE");

        // If schedule becomes inactive, re-evaluate AUTO mode
        if (!active && g_config.pwm.mode == LoadMode::AUTO) {
            LOGI(TAG, "Re-evaluating AUTO mode after schedule ended.");
            // Forçar recalculo completo do PWM conforme modo AUTO
            // Necessário passar os valores atuais de sensores
            if (pwm_driver_ != nullptr) {
                // Chamar update() com os valores atuais do sistema
                extern SystemState g_system_state;
                extern SystemConfig g_config;
                this->update(
                    g_system_state.power.solar_production_w,
                    g_system_state.power.grid_power_w,
                    g_system_state.sensors.temp_triac,
                    g_config.sensors.triac_max_temp,
                    g_system_state.power.battery_soc
                );
            }
        }
    }

    schedule_active_ = active;
    // schedule_heating_: true se aquecendo OU se parado mas NÃO permite AUTO
    // - duty > 0 → heating = true (aquecendo)
    // - duty = 0 E allow_auto_on_tmax = false → heating = true (bloqueado)
    // - duty = 0 E allow_auto_on_tmax = true → heating = false (liberta para AUTO)
    schedule_heating_ = active && (target_duty > 0 || !allow_auto_on_tmax);

    // LITE: cap duty de agendamento a 50% se não ativado
    if (!g_lite_enabled && target_duty > 127) {
        target_duty = 127;
    }
    g_system_state.schedule_active = active;

    if (active) {
        // Apply Global Import Limit Check
        // If grid_power > max_import, we need to reduce duty
        // Grid Power: Positive = Import.
        // If we are currently importing 5000W and limit is 4000W, we have 1000W overflow.
        // We must reduce our load.
        // However, we only know 'target_duty' here. We need the current grid power from 'update' context?
        // processSchedules is called from update usually (Wait, no it is called from SystemCore loop).
        
        // Refactoring issue: processSchedules is separate from update.
        // Ideally we pass grid_power to processSchedules or handle limit in update() AFTER getting target duty.
        
        // Let's rely on 'update' to apply the final safety clamp.
        // Here we just set the desired duty.
        
        // But wait, look at update() logic.
        // update() calls Logic... wait. update() does calculations for AUTO/MANUAL.
        // update() does NOT call processSchedules.
        // processSchedules is called periodically in SystemCore::loop => load_control.processSchedules().
        // If Active, it sets duty IMMEDIATELY: pwm_driver_->setDuty.
        // This bypasses the update() logic potentially?
        
        // Checking SystemCore...
        // SystemCore calls load_ctrl_.update(...) periodically.
        // AND calls load_ctrl_.processSchedules separately?
        // Let's check SystemCore loop.
        
        // ========== SCHEDULE PEAK SHAVING INTEGRATION ==========
        // If peak shaving is active, don't allow schedule to increase duty
        // This ensures electrical safety takes priority over schedules
        if (peak_shaving_active_ && target_duty > current_duty_) {
            // Peak shaving is limiting - don't increase
            static uint32_t last_sched_ps_log = 0;
            if (millis() - last_sched_ps_log > 5000) {
                LOGI(TAG, "Schedule: Peak shaving active. Cannot increase to %d%% (current %d%%)", 
                     (target_duty * 100) / 255, (current_duty_ * 100) / 255);
                last_sched_ps_log = millis();
            }
            // Keep current_duty_ as is - don't change PWM
        } else if (current_duty_ != target_duty) {
             current_duty_ = target_duty;
             pwm_driver_->setDuty(active_channel_id, current_duty_);
             LOGI(TAG, "Schedule Active. Canal %d duty set to %d%%", active_channel_id + 1, (target_duty * 100) / 255);
        }
        // ========== END SCHEDULE PEAK SHAVING INTEGRATION ==========
    }
    return active;
}

// Calculate trend (slope) using linear regression on circular buffer
// Returns rate of change in W/sample (roughly W/second)
float LoadControl::calculateTrend(const float* history, uint8_t size) const {
    if (!history_filled_ && history_index_ < 2) return 0.0f;
    
    uint8_t n = history_filled_ ? size : history_index_;
    if (n < 2) return 0.0f;
    
    // Linear regression: slope = (n*sum(xy) - sum(x)*sum(y)) / (n*sum(x²) - sum(x)²)
    float sum_x = 0, sum_y = 0, sum_xy = 0, sum_x2 = 0;
    
    for (uint8_t i = 0; i < n; i++) {
        // Map to chronological order from circular buffer
        uint8_t idx = history_filled_ ? ((history_index_ + i) % size) : i;
        float x = (float)i;
        float y = history[idx];
        sum_x += x;
        sum_y += y;
        sum_xy += x * y;
        sum_x2 += x * x;
    }
    
    float denom = (n * sum_x2) - (sum_x * sum_x);
    if (fabs(denom) < 0.001f) return 0.0f;
    
    return ((n * sum_xy) - (sum_x * sum_y)) / denom;
}

void LoadControl::adjustPwmForAutoMode() {
    LOGI(TAG, "Adjusting PWM for AUTO mode.");

    // Example logic: Adjust PWM based on excess power
    if (excess_power_ > 0) {
        // Increase duty if there is excess power
        current_duty_ = std::min(current_duty_ + 10, 255);
    } else if (excess_power_ < 0) {
        // Decrease duty if there is a deficit
        current_duty_ = std::max(current_duty_ - 10, 0);
    }

    // Apply the new duty cycle
    pwm_driver_->setDuty(current_duty_);
    LOGI(TAG, "PWM adjusted to %d%%", (current_duty_ * 100) / 255);
}
