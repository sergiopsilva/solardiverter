#include "tasks/load_control.h"
#include "config_manager.h"
#include "core/pro_activation.h"
#include "core/tariff_helper.h"
#include "logger.h"
#include "system_state.h"
#include "utils.h"
#include <cmath>
#include <time.h>

#define TAG "LOAD"

extern SystemConfig g_config;
extern SystemState g_system_state;

void LoadControl::init(PWMDriver& pwm, const PWMConfig& config) {
    pwm_driver_ = &pwm;
    config_ = config; // Still copies PWM config, but that's less dynamic usually
    last_update_ms_ = millis();
    last_data_change_ms_ = millis();  // Initialize to avoid false timeout at startup
    data_timeout_active_ = false;
    first_reading_received_ = false;  // Boot flag - wait for first power reading before enabling timeout
    previous_mode_ = g_config.pwm.mode;  // Initialize to current mode
    
    // Initialize PI-like control variables
    last_control_loop_ms_ = millis();
    grid_power_filtered_ = 0.0f;
    grid_filter_initialized_ = false;
    integral_accumulator_ = 0.0f;
    
    // FIX: Apply initial PWM for modes that should activate immediately after boot
    // This prevents delayed activation when waiting for first meter reading
    bool pwm_applied = false;
    
    // BOOST mode (MQTT or global config) - force max duty immediately
    if (g_system_state.boost_active && g_system_state.boost_duty > 0) {
        current_duty_ = g_system_state.boost_duty;
        applyDutyAll();
        LOGI(TAG, "Initialized in BOOST mode (MQTT) with PWM=%d%% (immediate activation)", 
             (current_duty_ * 100) / 255);
        pwm_applied = true;
    }
    
    // MANUAL mode GLOBAL - apply configured duty immediately
    if (g_config.pwm.mode == LoadMode::MANUAL && g_config.pwm.manual_duty > 0) {
        current_duty_ = g_config.pwm.manual_duty;
        applyDutyAll();
        LOGI(TAG, "Initialized in MANUAL mode (global) with PWM=%d%% (immediate activation)", 
             (current_duty_ * 100) / 255);
        pwm_applied = true;
    }
    
    // Per-channel BOOST or MANUAL - ALWAYS check (independent of global mode)
    for (uint8_t i = 0; i < 4; i++) {
        if (!g_config.pwm.channels[i].enabled) continue;
        
        // BOOST per-channel
        if (g_config.pwm.channels[i].mode == LoadMode::BOOST &&
            g_config.pwm.channels[i].boost_duty > 0) {
            applyDutyAll();
            LOGI(TAG, "Initialized with CH%d in BOOST mode (immediate activation)", i);
            pwm_applied = true;
            break;
        }
        
        // MANUAL per-channel
        if (g_config.pwm.channels[i].mode == LoadMode::MANUAL &&
            g_config.pwm.channels[i].manual_duty > 0) {
            applyDutyAll();
            LOGI(TAG, "Initialized with CH%d in MANUAL mode (immediate activation)", i);
            pwm_applied = true;
            break;
        }
    }
    
    // Check if there's an active schedule that should start immediately
    if (!pwm_applied && g_config.pwm.mode == LoadMode::AUTO) {
        time_t now_time = time(nullptr);
        if (now_time > 100000) {  // Basic sanity check (time is set, not 1970)
            struct tm timeinfo;
            localtime_r(&now_time, &timeinfo);
            
            // Check all schedules to see if any is active now
            for (uint8_t i = 0; i < 4; i++) {
                const ScheduleConfig& sched = g_config.schedules[i];
                if (!sched.enabled) continue;
                
                // Check day of week (0=Sunday, 1=Monday, ..., 6=Saturday)
                int dow = timeinfo.tm_wday;
                if (!(sched.days & (1 << dow))) continue;  // Check bitmask
                
                // Check if current time is within schedule window
                int now_minutes = timeinfo.tm_hour * 60 + timeinfo.tm_min;
                int start_minutes = sched.start_hour * 60 + sched.start_min;
                int end_minutes = sched.end_hour * 60 + sched.end_min;
                
                bool is_active = false;
                if (end_minutes > start_minutes) {
                    // Normal case: e.g., 08:00 - 18:00
                    is_active = (now_minutes >= start_minutes && now_minutes < end_minutes);
                } else {
                    // Overnight case: e.g., 22:00 - 06:00
                    is_active = (now_minutes >= start_minutes || now_minutes < end_minutes);
                }
                
                if (is_active && sched.pwm_duty > 0) {
                    current_duty_ = sched.pwm_duty;
                    schedule_active_ = true;
                    schedule_heating_ = true; // Schedule está a aquecer no arranque (coerente com update())
                    schedule_target_channel_ = sched.channel_id;
                    schedule_target_duty_ = sched.pwm_duty;
                    applyDutyAll();
                    LOGI(TAG, "Initialized with ACTIVE SCHEDULE #%d: PWM=%d%%, %02d:%02d-%02d:%02d (immediate activation)", 
                         i + 1, (current_duty_ * 100) / 255, 
                         sched.start_hour, sched.start_min, sched.end_hour, sched.end_min);
                    pwm_applied = true;
                    break;  // Only apply first active schedule
                }
            }
        }
    }
    
    if (!pwm_applied) {
        LOGI(TAG, "Initialized with PI-like control (80ms loop, P+I). Mode: %s",
             g_config.pwm.mode == LoadMode::AUTO ? "AUTO" : 
             g_config.pwm.mode == LoadMode::OFF ? "OFF" : "OTHER");
    }
    
    // ===== FIX: Validação de configuração de bandas de temperatura =====
    // Avisa o utilizador sobre conflitos potenciais entre bandas globais e per-canal,
    // e sobre conflitos MANUAL vs AUTO no mesmo canal.
    bool any_per_ch_water_band = false;
    for (uint8_t i = 0; i < 4; i++) {
        const PWMChannelConfig& ch = g_config.pwm.channels[i];
        if (!ch.enabled) continue;
        
        // Conflito MANUAL + AUTO no mesmo canal
        if (ch.manual_band_enabled && ch.auto_band_enabled) {
            LOGW(TAG, "CH%d: ambas bandas MANUAL+AUTO activas -> MANUAL tem precedencia (manual_band_min/max=%.1f/%.1f)", 
                 i + 1, ch.manual_band_min_C, ch.manual_band_max_C);
        }
        
        // Validação de range: max deve ser > min para cada banda
        if (ch.auto_band_enabled && ch.auto_band_max_C <= ch.auto_band_min_C) {
            LOGW(TAG, "CH%d: auto_band invalida (max=%.1f <= min=%.1f) -> banda desativada implicitamente", 
                 i + 1, ch.auto_band_max_C, ch.auto_band_min_C);
        }
        if (ch.manual_band_enabled && ch.manual_band_max_C <= ch.manual_band_min_C) {
            LOGW(TAG, "CH%d: manual_band invalida (max=%.1f <= min=%.1f) -> banda desativada implicitamente",
                 i + 1, ch.manual_band_max_C, ch.manual_band_min_C);
        }
        if (ch.temp_min_enabled && ch.temp_max_enabled && ch.temp_max_C <= ch.temp_min_C) {
            LOGW(TAG, "CH%d: temp_min(%.1f) >= temp_max(%.1f) -> proteccao termica pode ser inconsistente", 
                 i + 1, ch.temp_min_C, ch.temp_max_C);
        }
        
        // Detectar conflito com bandas globais
        if (strcmp(ch.temp_sensor_role, "water") == 0 && (ch.auto_band_enabled || ch.manual_band_enabled)) {
            any_per_ch_water_band = true;
        }
    }
    
    // Conflito banda GLOBAL + banda PER-CHANNEL no sensor "water"
    if (any_per_ch_water_band && (g_config.auto_temp_band_enabled || g_config.manual_temp_band_enabled)) {
        LOGW(TAG, "CONFLITO: bandas globais activas (auto=%d/manual=%d) coexistem com bandas per-canal no sensor 'water'. "
             "Per-canal aplicada PRIMEIRO; global pode causar comportamento duplicado. Recomenda-se desactivar uma.",
             g_config.auto_temp_band_enabled, g_config.manual_temp_band_enabled);
    }
    // ===== Fim validação =====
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
    
    // Clear PI-like control state
    integral_accumulator_ = 0.0f;
    
    // Keep current_duty_ - let new mode adjust gradually
    // This avoids aggressive jumps to 0 or target
    
    LOGI(TAG, "MODE CHANGED: State reset. PWM at %d%% - new mode will adjust.", (current_duty_ * 100) / 255);
}

void LoadControl::update(float solar_production, float grid_power, float triac_temp, float triac_max_temp, float battery_soc) {
    // ========================================================================
    // EMA FILTER FOR GRID POWER - Smooth oscillations before any processing
    // ========================================================================
    if (!grid_filter_initialized_) {
        grid_power_filtered_ = grid_power;  // Initialize with first reading
        grid_filter_initialized_ = true;
    } else {
        grid_power_filtered_ = (GRID_POWER_ALPHA * grid_power) + ((1.0f - GRID_POWER_ALPHA) * grid_power_filtered_);
    }
    // Use filtered value for all control decisions (raw value still used for stale detection)
    float grid_power_ctrl = grid_power_filtered_;
    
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
        // Reset integral on mode change
        integral_accumulator_ = 0.0f;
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
    //   7. MQTT Boost - External command (HA automation)
    //   8. Tariff Override - Cheap period forced heating
    //   9. Schedules - Time-based overrides
    //  10. AUTO/MANUAL - Normal operation
    // ========================================================================

    // 0. GLOBAL BOOST CHECK — highest priority, overrides even global mode OFF
    // Must be before mode OFF so OFF channels can still receive boost
    // EXCEPTIONS that always win over boost (hardware safety):
    //   - TRIAC overheat (thermal_cutoff_active_): enforced here before boost runs
    //   - Per-channel temp_max (ch_hot[]): enforced inside applyDutyAll()
    // v2.0 fix: duty 0 = boost sem efeito — não bloquear o controlo normal
    if (g_system_state.boost_active && g_system_state.boost_duty > 0) {
        // Always update and enforce TRIAC thermal protection (hardware safety, cannot be bypassed)
        if (!isnan(triac_temp) && triac_temp > 0.0f) {
            if (triac_temp >= triac_max_temp) {
                if (!thermal_cutoff_active_) {
                    LOGI(TAG, "BOOST: TRIAC THERMAL CUTOFF: %.1f°C >= %.1f°C — boost blocked", triac_temp, triac_max_temp);
                    thermal_cutoff_active_ = true;
                }
            } else if (thermal_cutoff_active_ && triac_temp < (triac_max_temp - 5.0f)) {
                thermal_cutoff_active_ = false;
            }
        }
        g_system_state.thermal_cutoff = thermal_cutoff_active_;
        if (thermal_cutoff_active_) {
            current_duty_ = 0;
            pwm_driver_->setDuty(0);
            excess_power_ = -grid_power;
            return;
        }

        uint8_t boost_target = g_system_state.boost_duty;
        // Respect peak shaving even during boost
        if (peak_shaving_active_ && boost_target > current_duty_) {
            // Don't increase during peak shaving
        } else if (current_duty_ != boost_target) {
            current_duty_ = boost_target;
            applyDutyAll();
            static uint32_t last_boost_log = 0;
            if (millis() - last_boost_log > 5000) {
                uint32_t remaining_s = (g_system_state.boost_end_ms - millis()) / 1000;
                LOGI(TAG, "BOOST active: PWM=%d%%, %dm%ds remaining",
                     (current_duty_ * 100) / 255, remaining_s / 60, remaining_s % 60);
                last_boost_log = millis();
            }
        }
        excess_power_ = -grid_power;
        g_system_state.min_temp_safety_active = false;  // Boost: secção min-temp não corre — limpar flag
        return;
    }

    // 1. MODE OFF CHECK (Highest Priority after boost)
    // Exception: if any channel is in per-channel BOOST mode, let applyDutyAll() handle it
    if (g_config.pwm.mode == LoadMode::OFF) {
        bool has_ch_boost = false;
        for (uint8_t i = 0; i < 4 && !has_ch_boost; i++) {
            if (g_config.pwm.channels[i].enabled && g_config.pwm.channels[i].mode == LoadMode::BOOST)
                has_ch_boost = true;
        }
        if (!has_ch_boost) {
            if (current_duty_ > 0 || g_system_state.ch_duty[0] > 0 || g_system_state.ch_duty[1] > 0
                || g_system_state.ch_duty[2] > 0 || g_system_state.ch_duty[3] > 0) {
                current_duty_ = 0;
                for (uint8_t i = 0; i < 4; i++) {
                    pwm_driver_->setDuty(i, 0);
                    g_system_state.ch_duty[i] = 0;
                }
                LOGI(TAG, "Mode OFF active. Forcing 0%%.");
            }
            excess_power_ = -grid_power;
            schedule_active_ = false;
            g_system_state.schedule_active = false;
            g_system_state.min_temp_safety_active = false;  // OFF: early return antes da secção min-temp — limpar flag
            return;
        }
        // Has per-channel BOOST: fall through to applyDutyAll() at end of function
        current_duty_ = 0;  // global stays 0; per-channel BOOST handled inside applyDutyAll()
        applyDutyAll();
        excess_power_ = -grid_power;
        return;
    }

    // 1.5 PRO ACTIVATION CHECK - AUTO mode limited to 60% without activation
    // Without PRO: AUTO works but limited to 153/255 (60%), same as MANUAL
    // (Check removed - limit applied at end of update() instead)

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
    
    // Track new readings across 100ms gate boundaries
    // Used to prevent multiple P-term adjustments on stale data
    static bool new_reading_pending = false;
    if (is_new_reading) {
        new_reading_pending = true;
    }

    // Method 2: Check power.last_update_ms (set by SystemCore when source has fresh data)
    // This catches cases where value doesn't change but source stopped responding
    uint32_t power_data_age = millis() - g_system_state.power.last_update_ms;
    
    // Mark first reading received when we get valid data
    if (!first_reading_received_ && g_system_state.power.last_update_ms > 0 && power_data_age < DATA_TIMEOUT_MS) {
        first_reading_received_ = true;
        LOGI(TAG, "First power reading received - timeout protection now active.");
    }
    
    // Only check timeout AFTER first reading received (prevents false timeout during boot/WiFi connection)
    bool power_data_stale = first_reading_received_ && 
                            (g_system_state.power.last_update_ms > 0) && 
                            (power_data_age > DATA_TIMEOUT_MS);
    
    // Clear timeout if source is responding (power.last_update_ms is fresh)
    // We rely on Method 2 only — Method 1 (value-change) gives false positives
    // when load is stable (e.g. 0W constant when clamps see no current).
    if (data_timeout_active_ && !power_data_stale) {
        LOGI(TAG, "DATA TIMEOUT CLEARED: Communication restored.");
        data_timeout_active_ = false;
        g_system_state.data_timeout = false;
    }
    
    // DATA TIMEOUT: Only Method 2 (source not updating last_update_ms) triggers timeout.
    // Method 1 (no value change) was removed because constant readings (e.g. 0W) are valid.
    bool timeout_condition = power_data_stale;
    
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

        // THERMAL PROTECTION during DATA TIMEOUT (hardware safety, always active)
        if (!isnan(triac_temp) && triac_temp > 0.0f) {
            if (triac_temp >= triac_max_temp) {
                if (!thermal_cutoff_active_) {
                    LOGI(TAG, "TIMEOUT+THERMAL CUTOFF: Triac %.1fC >= %.1fC", triac_temp, triac_max_temp);
                    thermal_cutoff_active_ = true;
                }
            } else if (thermal_cutoff_active_ && triac_temp < (triac_max_temp - 5.0f)) {
                thermal_cutoff_active_ = false;
            }
        }
        g_system_state.thermal_cutoff = thermal_cutoff_active_;
        if (thermal_cutoff_active_) {
            current_duty_ = 0;
            pwm_driver_->setDuty(0);
            excess_power_ = 0;
            return;
        }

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
            applyDutyAll();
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
        g_system_state.min_temp_safety_active = false;  // DATA TIMEOUT bloqueia AUTO — limpar flag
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
    // Only enforce if we have a valid temperature reading (not NAN = no sensor configured)
    if (!isnan(triac_temp) && triac_temp > 0.0f) {
        if (triac_temp >= triac_max_temp) {
            if (!thermal_cutoff_active_) {
                LOGI(TAG, "THERMAL CUTOFF ACTIVE: Triac %.1fC >= %.1fC", triac_temp, triac_max_temp);
                thermal_cutoff_active_ = true;
            }
        } else if (thermal_cutoff_active_ && triac_temp < (triac_max_temp - 5.0f)) {
            LOGI(TAG, "THERMAL CUTOFF RELEASED: Triac %.1fC", triac_temp);
            thermal_cutoff_active_ = false;
        }
    }

    // Update global state for UI
    g_system_state.thermal_cutoff = thermal_cutoff_active_;
    
    if (thermal_cutoff_active_) {
        current_duty_ = 0;
        pwm_driver_->setDuty(0);
        excess_power_ = -grid_power;
        g_system_state.min_temp_safety_active = false;  // Corte térmico bloqueia — limpar flag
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
    
    // Only operate in AUTO mode — MANUAL/SCHEDULE/BOOST are explicit user control, safety net not needed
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

    // ========== IMMEDIATE MANUAL TEMP BAND LOW FORCE ==========
    // If manual mode is active and temp < min, force PWM to manual_duty immediately.
    // This mirrors the HIGH cutoff above — both are hard overrides for MANUAL mode.
    if (g_config.pwm.mode == LoadMode::MANUAL && manual_temp_band_low_active) {
        uint8_t target = g_config.pwm.manual_duty;
        if (target < 1) target = 128;  // Fallback: 50% if manual_duty is 0
        if (current_duty_ != target) {
            current_duty_ = target;
            applyDutyAll();
            static uint32_t last_low_log = 0;
            if (millis() - last_low_log > 10000) {
                LOGI(TAG, "MANUAL TempBand LOW FORCE: temp < min. PWM forced to %d%%", (target * 100) / 255);
                last_low_log = millis();
            }
        }
        excess_power_ = -grid_power;
        return;
    }
    // ========== END IMMEDIATE MANUAL TEMP BAND LOW FORCE ==========
    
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
    
    // ========== MODE TRANSITION RAPID DESCENT ==========
    // When mode changes (e.g., MANUAL→AUTO) with current_duty_ > 0 and no/little excess,
    // descend quickly without waiting for the slow PI algorithm or peak shaving steps.
    // This fires BEFORE peak shaving to avoid being rate-limited to 1-3 steps per 100ms.
    {
        static bool trans_descent_active = false;
        static uint8_t trans_descent_target = 0;
        static uint32_t trans_descent_start_ms = 0;
        const int TRANS_STEP = 20;          // ~8% per 100ms — ~0.9s from 70%→0%
        const uint32_t TRANS_TIMEOUT_MS = 10000; // Safety timeout: 10s

        // Trigger: mode just changed and PWM needs to come down
        if (mode_just_changed_ && current_duty_ > 0) {
            float rd_rated = g_config.pwm.rated_load_w;
            if (rd_rated < 100.0f) rd_rated = 2000.0f;
            float threshold_w = g_config.excess_power_threshold_w;
            // Erro residual de setpoint da rede (positivo = consumir mais)
            float control_err = (-threshold_w) - grid_power;
            if (control_err <= 0) {
                trans_descent_target = g_config.pwm.min_duty;
            } else {
                float d = (control_err / rd_rated) * 255.0f;
                if (d < 0.0f) d = 0.0f;
                if (d > g_config.pwm.max_duty) d = g_config.pwm.max_duty;
                trans_descent_target = (uint8_t)d;
                if (trans_descent_target < g_config.pwm.min_duty) trans_descent_target = g_config.pwm.min_duty;
            }
            if (current_duty_ > trans_descent_target) {
                trans_descent_active = true;
                trans_descent_start_ms = millis();
                LOGI(TAG, "MODE TRANS DESCENT: %d%% -> %d%% (control_err≈%.0fW)",
                     (current_duty_ * 100) / 255, (trans_descent_target * 100) / 255, control_err);
            }
        }

        if (trans_descent_active) {
            uint32_t elapsed = millis() - trans_descent_start_ms;
            if (current_duty_ <= trans_descent_target || elapsed > TRANS_TIMEOUT_MS) {
                LOGI(TAG, "MODE TRANS DESCENT END: %d%%", (current_duty_ * 100) / 255);
                trans_descent_active = false;
            } else {
                int new_d = (int)current_duty_ - TRANS_STEP;
                if (new_d < (int)trans_descent_target) new_d = trans_descent_target;
                current_duty_ = (uint8_t)new_d;
                applyDutyAll();
                excess_power_ = -grid_power;
                return;  // Bypass peak shaving and PI — handle only rapid descent this cycle
            }
        }
    }
    // ========== END MODE TRANSITION RAPID DESCENT ==========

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
                applyDutyAll();
            }
        }
        // Informar que o min-temp está bloqueado por peak shaving (potência contratada)
        if (min_temp_floor_ > 0) {
            static uint32_t last_ps_mintemp_log = 0;
            if (millis() - last_ps_mintemp_log > 30000) {
                LOGW(TAG, "Peak Shaving sobrepõe-se ao MinTemp (importação %.0fW > %.0fW)",
                     grid_power, peak_shave_threshold);
                last_ps_mintemp_log = millis();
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
                applyDutyAll();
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

    // ========== MQTT BOOST OVERRIDE ==========
    // (Handled at top of update() before mode OFF — see section 0 above)
    // ========== END MQTT BOOST ==========

    // ========== TARIFF OVERRIDE ==========
    // During cheap periods (vazio/super-vazio), force heating if configured
    // During expensive periods (ponta), limit PWM if configured
    if (g_config.tariff.type != TariffType::NONE) {
        TariffPeriod period = g_system_state.current_tariff_period;
        
        bool tariff_force = false;
        uint8_t tariff_duty = 0;
        float tariff_temp_max = 65.0f;
        
        if (period == TariffPeriod::SUPER_VAZIO && g_config.tariff.force_heat_super_vazio) {
            tariff_force = true;
            tariff_duty = g_config.tariff.super_vazio_pwm;
            tariff_temp_max = g_config.tariff.super_vazio_temp_max;
        } else if (period == TariffPeriod::VAZIO && g_config.tariff.force_heat_vazio) {
            tariff_force = true;
            tariff_duty = g_config.tariff.vazio_pwm;
            tariff_temp_max = g_config.tariff.vazio_temp_max;
        }
        
        if (tariff_force) {
            // Check temperature limit
            float water_temp = g_system_state.sensors.temp_water;
            bool sensor_ok = !g_system_state.sensors.water_sensor_error && 
                             water_temp > -50.0f && water_temp < 150.0f;
            
            if (sensor_ok && water_temp >= tariff_temp_max) {
                // Temp reached - stop tariff heating
                g_system_state.tariff_heating_active = false;
            } else {
                // Heat at configured duty
                if (!peak_shaving_active_ || tariff_duty <= current_duty_) {
                    if (current_duty_ != tariff_duty) {
                        current_duty_ = tariff_duty;
                        applyDutyAll();
                    }
                    g_system_state.tariff_heating_active = true;
                    static uint32_t last_tariff_log = 0;
                    if (millis() - last_tariff_log > 10000) {
                        LOGI(TAG, "TARIFF %s: Forcing PWM=%d%%, Temp=%.1f/%.1f°C",
                             TariffHelper::periodName(period),
                             (current_duty_ * 100) / 255, water_temp, tariff_temp_max);
                        last_tariff_log = millis();
                    }
                    excess_power_ = -grid_power;
                    return;
                }
            }
        } else {
            g_system_state.tariff_heating_active = false;
        }
        
        // Ponta limitation (even in AUTO/MANUAL)
        if (period == TariffPeriod::PONTA && g_config.tariff.limit_ponta) {
            uint8_t ponta_max = g_config.tariff.ponta_max_pwm;
            if (current_duty_ > ponta_max) {
                current_duty_ = ponta_max;
                applyDutyAll();
                static uint32_t last_ponta_log = 0;
                if (millis() - last_ponta_log > 10000) {
                    LOGI(TAG, "TARIFF Ponta: Limiting PWM to %d%%", (ponta_max * 100) / 255);
                    last_ponta_log = millis();
                }
            }
            // Don't return - let AUTO/MANUAL continue but with the cap applied after
        }
    }
    // ========== END TARIFF OVERRIDE ==========

    // Schedule Override — só bloqueia o AUTO quando o schedule está a aquecer ou
    // mantém o canal bloqueado. Se o schedule libertou o canal para AUTO
    // (use_auto_on_tmax=true e T >= temp_max), deixa o AUTO correr para
    // aproveitar o excedente solar durante o resto da janela.
    if (schedule_active_ && schedule_heating_) {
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

        // Min-temp safety sobrepõe-se ao agendamento (duty mínimo = floor)
        if (min_temp_floor_ > 0 && g_config.min_temp_override_all && !peak_shaving_active_) {
            if (current_duty_ < min_temp_floor_) {
                current_duty_ = min_temp_floor_;
                applyDutyAll();
                LOGI(TAG, "Schedule: duty raised to %d%% (min_temp override)",
                     (min_temp_floor_ * 100) / 255);
            }
        }
        
        excess_power_ = -grid_power; // Consistent: positive = exporting
        return;
    }

    // Verificar se a bateria tem carga suficiente (se configurado E se há bateria)
    // Só aplica se: min_battery_soc < 100 (está configurado) E battery_soc é válido (> 0)
    bool battery_protection_enabled = (g_config.min_battery_soc < 100.0f) && (battery_soc > 0.0f);
    // Min-temp safety (segurança da água) sobrepõe-se à proteção de bateria quando ativa
    bool min_temp_override = (min_temp_floor_ > 0) && g_config.min_temp_override_all;
    if (g_config.pwm.mode == LoadMode::AUTO && battery_protection_enabled &&
        battery_soc < g_config.min_battery_soc && !min_temp_override) {
        // Se SOC menor que o mínimo configurado, desliga carga (prioriza bateria)
        if (current_duty_ > 0) {
            current_duty_ = 0;
            applyDutyAll(); // Clear all channels (single or cascade)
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
    float grid_export = -grid_power_ctrl; // Positive = exporting to grid (uses filtered value)
    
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
        // FIX (build 15): se a rede está a IMPORTAR (grid_power_ctrl > 0), não há
        // excedente solar disponível — o solar está todo a alimentar casa + bateria.
        // Desviar o carregamento da bateria aumentaria a importação da rede.
        // Sintoma reportado: bateria a carregar + casa a importar → PWM "preso" a
        // 100% e a aquecer sem excedente (e sem min-temp/agendamento ativos).
        if (grid_power_ctrl > 20.0f) {
            total_excess = 0.0f;
        }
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
        // (exceção: min-temp safety ativa com override — água fria tem prioridade)
        bool is_discharging_now = battery_power < -g_config.battery_discharge_threshold_w;
        bool is_discharging_avg = battery_power_avg_ < -g_config.battery_discharge_threshold_w;
        
        if ((is_discharging_now || is_discharging_avg) && !min_temp_override) {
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
            applyDutyAll();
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
        
        applyDutyAll();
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
            applyDutyAll();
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
        // control_error = (-threshold) - grid_power_ctrl > 0  <=>  grid_power_ctrl < -threshold
        if (grid_power_ctrl < -g_config.excess_power_threshold_w) {
            // There's excess - ramp up gradually
            const int STAB_RAMP_STEP = 5;  // ~2% per cycle
            int new_duty = current_duty_ + STAB_RAMP_STEP;
            if (new_duty > g_config.pwm.max_duty) new_duty = g_config.pwm.max_duty;
            
            // Limit to what we can safely consume (erro residual sobre o setpoint)
            float rated_load_w = g_config.pwm.rated_load_w;
            if (rated_load_w < 100.0f) rated_load_w = 2000.0f;
            float control_error = (-g_config.excess_power_threshold_w) - grid_power_ctrl;
            float max_duty_for_excess = (control_error / rated_load_w) * 255.0f;
            if (new_duty > (int)max_duty_for_excess) new_duty = (int)max_duty_for_excess;
            
            if (new_duty != current_duty_) {
                current_duty_ = new_duty;
                applyDutyAll();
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
            applyDutyAll();
            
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
    
    // ========== BATTERY ADJUSTMENT BLOCK (DISABLED) ==========
    // Previously added offset to threshold when battery charging.
    // REMOVED: This caused systematic offset from setpoint.
    // Battery priority mode already handles battery vs PWM competition.
    // Keeping code commented for reference:
    // if (batt_power_valid_ && battery_power > 0) {
    //     float batt_adjustment = battery_power * 0.10f;
    //     batt_adjustment = fmin(batt_adjustment, 200.0f);
    //     threshold += batt_adjustment;
    //     // e.g., charging 1000W -> threshold becomes 50W + 100W = 150W
    // }
    // ========== END BATTERY ADJUSTMENT BLOCK ==========
    
    // NOTE: o erro de controlo (grid setpoint) é calculado mais abaixo, no
    // algoritmo PI-like, como `erro = (-threshold) - grid_power_ctrl`.
    // (deviation/abs_deviation antigas, baseadas em excess_power_ - threshold,
    //  foram removidas por serem código morto após o loop fixo de 100ms.)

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
        
        // Calculate target duty based on current grid setpoint error and rated load power
        float rated_load_w = g_config.pwm.rated_load_w;
        if (rated_load_w < 100.0f) rated_load_w = 2000.0f;  // Default 2kW if not set
        
        // Erro residual de setpoint da rede (positivo = consumir mais)
        float rapid_err = (-threshold) - grid_power_ctrl;
        
        if (rapid_err <= 0) {
            // Rede no setpoint ou a importar demais - ir para min_duty
            rapid_descent_target = g_config.pwm.min_duty;
        } else {
            // Erro positivo: rede a exportar demais / importar de menos - duty proporcional
            float duty_ratio = rapid_err / rated_load_w;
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
                applyDutyAll();
            }
            excess_power_ = -grid_power;  // Update for display
            return;  // Exit early - don't run normal algorithm during rapid descent
        }
    }
    // ========== END MIN_TEMP RAPID DESCENT ==========
    
    // ========== FIXED 100ms CONTROL LOOP ==========
    // Consistent timing for precise PI-like control
    uint32_t now_ms = millis();
    if (!mode_just_changed_ && (now_ms - last_control_loop_ms_) < CONTROL_LOOP_MS) {
        return;  // Too soon - wait for next 100ms cycle
    }
    last_control_loop_ms_ = now_ms;
    // ========== END FIXED CONTROL LOOP ==========
    
    // Check if we're in battery priority stabilization period (waiting for sun to be stable)
    bool block_pwm_increase = false;
    if (g_config.battery_priority_mode) {
        bool stable_period = (now_ms - last_batt_discharge_ms_) > BATT_STABLE_TIME_MS;
        if (!stable_period && last_batt_discharge_ms_ > 0) {
            block_pwm_increase = true; // Don't increase PWM while waiting for stable sun
        }
        
        // Also block increase if solar is dropping significantly (predictive)
        if (solar_trend_ < -50.0f) { // Solar dropping more than 50W/s
            block_pwm_increase = true;
        }
    }
    
    // ========== PI-LIKE CONTROL ALGORITHM ==========
    // Uses filtered grid power for smooth control
    // P-term: Proportional gain based on error magnitude
    // I-term: Integral accumulator for eliminating residual error
    
    // Calculate error: positive = exporting (need to increase PWM)
    //                  negative = importing (need to decrease PWM)
    // ========== GRID SETPOINT CONTROL ==========
    // O limiar é o alvo de potência da rede (grid target):
    //   +150W -> garantir 150W de exportação (grid_power = -150)
    //   0W    -> exportação zero (grid_power = 0)
    //   -700W -> garantir 700W de importação (grid_power = +700)
    // grid_power_ctrl: positivo = importar, negativo = exportar.
    // erro > 0 => rede está a exportar demais / importar de menos => consumir MAIS
    // erro < 0 => rede está a importar demais => consumir MENOS
    float grid_setpoint = -threshold;
    float erro = grid_setpoint - grid_power_ctrl;
    // ========== END GRID SETPOINT CONTROL ==========
    float abs_erro_pre = fabs(erro);  // Pre-check for coarse seek
    
    // ========== COARSE SEEK MODE ==========
    // When far from setpoint, calculate proportional target duty and jump to 65%
    // of it immediately. Only fires on NEW readings to prevent stacking jumps
    // on stale data. Upward only — downward handled by P-term.
    {
        float rated_load_w = g_config.pwm.rated_load_w;
        if (rated_load_w < 100.0f) rated_load_w = 2000.0f;
        
        // Track real reading interval dynamically (source-agnostic).
        // Sources with slow polling (≥2s: Modbus TCP, Shelly EM gen1, etc.) are unsafe
        // for COARSE SEEK: heater responds immediately but feedback only arrives seconds
        // later → COARSE SEEK fires again on the next reading → overshoot/undershoot.
        // Sources with fast polling (<2s: Gen3, PRO, MQTT, etc.) can use COARSE SEEK safely.
        static uint32_t cs_last_reading_ms = 0;
        static uint32_t cs_reading_interval_ms = 0;
        if (is_new_reading) {
            uint32_t t = millis();
            if (cs_last_reading_ms > 0) {
                cs_reading_interval_ms = t - cs_last_reading_ms;
            }
            cs_last_reading_ms = t;
        }
        const bool source_too_slow_for_coarse = (cs_reading_interval_ms >= 2000);
        if (abs_erro_pre > 300.0f && new_reading_pending && !slow_source && !source_too_slow_for_coarse && !block_pwm_increase && !peak_shaving_active_) {
            float target_duty_f = current_duty_ + (erro / rated_load_w) * 255.0f;
            if (target_duty_f < 0) target_duty_f = 0;
            if (target_duty_f > g_config.pwm.max_duty) target_duty_f = g_config.pwm.max_duty;
            
            int target_duty = (int)target_duty_f;
            int duty_gap = target_duty - (int)current_duty_;
            
            // Only fire UPWARD (duty_gap > 20). Downward is handled by
            // normal proportional steps which is safer.
            if (duty_gap > 20) {
                int jump = (int)(duty_gap * 0.65f);  // 65% of the way (conservative)
                int new_coarse = (int)current_duty_ + jump;
                
                if (new_coarse < g_config.pwm.min_duty) new_coarse = g_config.pwm.min_duty;
                if (new_coarse > g_config.pwm.max_duty) new_coarse = g_config.pwm.max_duty;
                
                LOGI(TAG, "COARSE SEEK: excess=%.0fW, gap=%d, jump=%d, duty %d%% -> %d%%",
                     excess_power_, duty_gap, jump,
                     (current_duty_ * 100) / 255, (new_coarse * 100) / 255);
                
                current_duty_ = (uint8_t)new_coarse;
                applyDutyAll();
                
                // Reset integral and direction tracking
                integral_accumulator_ = 0.0f;
                new_reading_pending = false;  // Consumed
                
                excess_power_ = -grid_power;
                return;
            }
        }
    }
    // ========== END COARSE SEEK ==========
    
    // ========== ZERO-CROSSING MODE DETECTION ==========
    // When frequency <= 20Hz, hardware has limited levels (e.g., 10Hz = 10 levels)
    // Adapt algorithm to work with real hardware levels instead of 255 steps
    float pwm_freq = g_config.pwm.frequency;
    bool zero_crossing_mode = (pwm_freq <= 20.0f);
    
    // Calculate real levels available: levels = freq / (grid_freq/2) for zero-crossing
    // At 50Hz grid: 10Hz PWM = 10 levels, 20Hz = 20 levels, 50Hz = 50 levels
    int real_levels = (int)(pwm_freq * 2.0f);  // Approximate for 50Hz grid
    if (real_levels < 10) real_levels = 10;
    if (real_levels > 255) real_levels = 255;
    
    // Steps per level: how many duty steps (0-255) make one real level
    int steps_per_level = 255 / real_levels;  // e.g., 10Hz = 25 steps per level
    
    // ========== P-TERM: PROPORTIONAL GAIN ==========
    float abs_erro = fabs(erro);
    int p_delta = 0;
    
    // ========== GRID STABILITY DETECTION ==========
    // Track grid power over last few readings to detect instability
    // If grid is changing rapidly, wait before adjusting
    static float grid_history[5] = {0, 0, 0, 0, 0};
    static uint8_t grid_history_idx = 0;
    
    // Update history (every call = 100ms, so 5 samples = 500ms window)
    grid_history[grid_history_idx] = erro;
    grid_history_idx = (grid_history_idx + 1) % 5;
    
    // Calculate grid instability (max variation in window)
    float grid_min = grid_history[0], grid_max = grid_history[0];
    for (int i = 1; i < 5; i++) {
        if (grid_history[i] < grid_min) grid_min = grid_history[i];
        if (grid_history[i] > grid_max) grid_max = grid_history[i];
    }
    float grid_variation = grid_max - grid_min;
    
    // Determine if grid is stable enough to make adjustments
    // If variation > 200W in last 500ms, grid is too unstable
    bool grid_unstable = (grid_variation > 200.0f);
    
    // Cooldown counter - skip cycles when near setpoint to wait for feedback
    // At 100ms loop, cooldown of 15 = 1.5s wait for power meter update
    static uint8_t near_target_cooldown = 0;
    
    // If grid is unstable, add cooldown to wait for it to settle
    if (grid_unstable && near_target_cooldown < 15) {
        near_target_cooldown = 15;  // Wait 1.5s for grid to stabilize
    }
    
    // Direction tracking for anti-overshoot
    // Detects if error changed sign (we crossed the setpoint)
    static float last_erro = 0.0f;
    static uint8_t direction_changes = 0;
    bool crossed_setpoint = (erro * last_erro < 0) && (abs_erro > 10.0f);
    
    if (crossed_setpoint) {
        direction_changes++;
        // Small cooldown to let system settle — no instant PWM correction
        // (instant corrections amplified oscillation: jump down → export spike → jump up)
        if (near_target_cooldown < 5) near_target_cooldown = 5;  // 500ms settle
    }
    last_erro = erro;
    
    // Reset direction counter if stable for a while
    static uint8_t stable_counter = 0;
    if (abs_erro < 100.0f && !crossed_setpoint && !grid_unstable) {
        stable_counter++;
        if (stable_counter > 50) {  // 5 seconds stable
            direction_changes = 0;
            stable_counter = 50;  // cap
        }
    } else {
        stable_counter = 0;
    }
    
    if (zero_crossing_mode) {
        // ========== ZERO-CROSSING MODE (freq <= 20Hz) ==========
        // CONSERVATIVE: Always max 1 level per adjustment
        // Wait for feedback before next adjustment
        
        // Deadband: configurable via WebUI, minimum 50W for 10Hz stability
        float deadband = fmax(g_config.hysteresis_w, 50.0f);
        
        // If oscillating or unstable, widen deadband
        if (direction_changes >= 2 || grid_unstable) {
            deadband = fmax(deadband, 100.0f);  // Wider acceptance band
        }
        
        // Adaptive cooldown and step size based on distance from target
        // Far from target = faster response (2 levels, short cooldown)
        // Close to target = careful (1 level, longer cooldown)
        uint8_t base_cooldown;
        int levels_to_adjust;
        
        if (abs_erro > 600.0f) {
            // Very far from target - aggressive response
            base_cooldown = 10;  // 1.0s - fast response
            levels_to_adjust = 2;  // 2 levels at once (~400W for 2kW load)
        } else if (abs_erro > 400.0f) {
            base_cooldown = 12;  // 1.2s
            levels_to_adjust = 2;  // Still 2 levels
        } else if (abs_erro > 200.0f) {
            base_cooldown = 15;  // 1.5s
            levels_to_adjust = 1;  // 1 level - getting closer
        } else if (abs_erro > 100.0f) {
            base_cooldown = 18;  // 1.8s - approaching
            levels_to_adjust = 1;
        } else {
            base_cooldown = 20;  // 2.0s - very close, be careful
            levels_to_adjust = 1;
        }
        
        // Zone control with adaptive levels
        if (abs_erro < deadband) {
            // Within deadband - accept as "on target"
            p_delta = 0;
            if (near_target_cooldown > 0) near_target_cooldown--;
            
        } else if (near_target_cooldown > 0) {
            // Still in cooldown - wait for feedback
            near_target_cooldown--;
            p_delta = 0;
            
        } else {
            // Ready to adjust: 1 or 2 levels based on error
            p_delta = steps_per_level * levels_to_adjust;
            near_target_cooldown = base_cooldown;
            
            // Log adjustment
            ESP_LOGD(TAG, "ZC: Adjust %d level(s), erro=%.0fW, cooldown=%d, unstable=%d", 
                     levels_to_adjust, erro, base_cooldown, grid_unstable ? 1 : 0);
        }
        
        // Apply direction
        if (erro < 0) {
            p_delta = -p_delta;
        }
        
    } else {
        // ========== HIGH-RESOLUTION MODE (freq > 20Hz) ==========
        // Proportional steps based on rated_load_w for auto-scaling
        // watts_per_step = rated_load_w / 255 (e.g., ~7.8W for 2kW load)
        //
        // KEY: Only apply P-term on NEW readings to prevent multiple
        // adjustments on stale data (meter updates every 1-5s, loop runs
        // at 100ms). Between readings, only I-term provides slow correction.
        // Exception: very large errors (>400W) can adjust between readings.
        
        float rated_load_steps = g_config.pwm.rated_load_w;
        if (rated_load_steps < 100.0f) rated_load_steps = 2000.0f;
        float wps = rated_load_steps / 255.0f;  // watts per step
        
        // Gate P-term on new readings to prevent stale-data overshoot
        static uint8_t stale_adjust_cooldown = 0;
        bool allow_p_term = new_reading_pending;
        
        // Shelly 3EM polls every 3s: extra P-terms on stale data cause overshoot/oscillation.
        // For all other sources, allow safety adjustment on large errors (original behaviour).
        const bool is_shelly_3em = (strncmp(g_config.source.type, "shelly_3em", 10) == 0);
        if (!is_shelly_3em) {
            // Original behaviour: allow adjustment between readings for large errors
            if (!allow_p_term && abs_erro > 400.0f && stale_adjust_cooldown == 0) {
                allow_p_term = true;
                stale_adjust_cooldown = 5;  // Wait 500ms before next stale adjustment
            }
            if (stale_adjust_cooldown > 0) stale_adjust_cooldown--;
        }
        if (new_reading_pending) {
            stale_adjust_cooldown = 0;  // Reset on new reading
            new_reading_pending = false;
        }
        
        if (!allow_p_term) {
            p_delta = 0;  // No new data — skip P-term
            
        } else if (abs_erro > 500.0f) {
            // Very far: 25% of deviation per cycle
            p_delta = (int)(abs_erro * 0.25f / wps);
            int max_p = (int)(rated_load_steps * 0.08f / wps);
            if (max_p < 10) max_p = 10;
            if (p_delta > max_p) p_delta = max_p;
            near_target_cooldown = 0;
            
        } else if (abs_erro > 300.0f) {
            p_delta = (int)(abs_erro * 0.15f / wps);
            if (p_delta > 6) p_delta = 6;
            if (p_delta < 1) p_delta = 1;
            near_target_cooldown = 0;
            
        } else if (abs_erro > 150.0f) {
            p_delta = (int)(abs_erro * 0.10f / wps);
            if (p_delta > 3) p_delta = 3;
            if (p_delta < 1) p_delta = 1;
            near_target_cooldown = 0;
            
        } else if (abs_erro > 80.0f) {
            p_delta = (int)(abs_erro * 0.08f / wps);
            if (p_delta > 2) p_delta = 2;
            if (p_delta < 1) p_delta = 1;
            near_target_cooldown = 0;
            
        } else if (abs_erro > 40.0f) {
            if (near_target_cooldown > 0) {
                near_target_cooldown--;
                p_delta = 0;
            } else {
                p_delta = 1;
                near_target_cooldown = 3;  // 300ms between adjustments
            }
            
        } else if (abs_erro > 15.0f) {
            if (near_target_cooldown > 0) {
                near_target_cooldown--;
                p_delta = 0;
            } else {
                p_delta = 1;
                near_target_cooldown = 5;  // 500ms between adjustments
            }
            
        } else {
            p_delta = 0;
            if (near_target_cooldown > 0) near_target_cooldown--;
        }
        
        // Apply direction — symmetric response
        // (asymmetric multiplier removed: amplified oscillation)
        if (erro < 0) {
            p_delta = -p_delta;
        }
    }
    
    // ========== END P-TERM ==========
    
    // ========== I-TERM: INTEGRAL ACCUMULATOR ==========
    // Slow accumulator for precision - eliminates residual offset
    // NOTE: In zero-crossing mode, I-term is less useful (only 10 levels)
    
    int i_delta = 0;
    
    if (zero_crossing_mode) {
        // In zero-crossing mode, I-term has minimal effect
        // Only accumulate if close to target for extended time
        if (abs_erro > 30.0f && abs_erro <= 100.0f) {
            float rate = INTEGRAL_RATE * 0.3f;  // Very slow
            if (erro > 0) {
                integral_accumulator_ += rate;
            } else {
                integral_accumulator_ -= rate;
            }
        } else {
            integral_accumulator_ *= 0.85f;  // Fast decay
        }
        
        // Clamp to one level max
        float max_i = (float)steps_per_level;
        if (integral_accumulator_ > max_i) integral_accumulator_ = max_i;
        if (integral_accumulator_ < -max_i) integral_accumulator_ = -max_i;
        
        // Only apply if accumulated a full level
        if (integral_accumulator_ >= steps_per_level) {
            i_delta = steps_per_level;
            integral_accumulator_ = 0;
        } else if (integral_accumulator_ <= -steps_per_level) {
            i_delta = -steps_per_level;
            integral_accumulator_ = 0;
        }
        
    } else {
        // High-resolution mode: I-term behavior
        // Shelly 3EM only: skip I-term between readings to prevent windup.
        // 30 cycles × rate accumulate before any feedback arrives (3s polling).
        // All other sources keep the original behaviour.
        const bool is_shelly_3em_i = (strncmp(g_config.source.type, "shelly_3em", 10) == 0);
        if (is_shelly_3em_i && !is_new_reading) {
            i_delta = 0;  // Shelly 3EM: no accumulation between readings
        } else {
            if (abs_erro > 8.0f && abs_erro <= 80.0f) {
                float rate = INTEGRAL_RATE * (abs_erro / 50.0f);
                if (rate > 1.0f) rate = 1.0f;
                
                if (near_target_cooldown > 0 && p_delta == 0) {
                    rate *= 0.5f;
                }
                
                if (erro > 0) {
                    integral_accumulator_ += rate;
                } else {
                    integral_accumulator_ -= rate;
                }
            } else if (abs_erro <= 8.0f) {
                integral_accumulator_ *= 0.92f;
            } else {
                integral_accumulator_ *= 0.90f;
            }
            
            if (integral_accumulator_ > 15.0f) integral_accumulator_ = 15.0f;
            if (integral_accumulator_ < -15.0f) integral_accumulator_ = -15.0f;
            
            i_delta = (int)integral_accumulator_;
        }
    }
    
    // Reset accumulator if error changes sign significantly
    static float last_erro_sign = 0.0f;
    if ((erro > 20.0f && last_erro_sign < -20.0f) || (erro < -20.0f && last_erro_sign > 20.0f)) {
        integral_accumulator_ = 0.0f;
    }
    last_erro_sign = erro;
    // ========== END I-TERM ==========
    
    // Combine P and I terms
    int total_delta = p_delta + i_delta;
    
    // ========== FINAL NEAR-TARGET LIMITER ==========
    // When close to setpoint, cap total change to avoid oscillation
    if (zero_crossing_mode) {
        // In zero-crossing mode, limit to 1 level near target
        if (abs_erro < 150.0f) {
            if (total_delta > steps_per_level) total_delta = steps_per_level;
            if (total_delta < -steps_per_level) total_delta = -steps_per_level;
        }
    } else {
        // High-resolution mode: fine limits
        if (abs_erro < 60.0f) {
            if (total_delta > 2) total_delta = 2;
            if (total_delta < -2) total_delta = -2;
        }
        if (abs_erro < 30.0f) {
            if (total_delta > 1) total_delta = 1;
            if (total_delta < -1) total_delta = -1;
        }
    }
    
    // ========== SAFETY MODIFIERS ==========
    // Apply battery priority and peak shaving limits
    
    // Block increases during battery priority stabilization
    if (block_pwm_increase && total_delta > 0) {
        total_delta = 0;
    }
    
    // Trend-based modifier: if solar dropping fast, allow faster decrease
    if (g_config.battery_priority_mode && history_filled_) {
        if (solar_trend_ < -100.0f && total_delta < 0) {
            total_delta = (int)(total_delta * 1.5f);  // 50% faster decrease
        }
    }
    
    // Slow source damping: limit step size when data is stale
    // But allow faster response for large errors (>500W)
    if (slow_source && abs_erro < 500.0f) {
        if (total_delta > MAX_SLOW_STEP) total_delta = MAX_SLOW_STEP;
        if (total_delta < -MAX_SLOW_STEP) total_delta = -MAX_SLOW_STEP;
        
        // Only limit to 1 step when very stale AND error is small
        if (stale_reading_count_ > 15 && !is_new_reading && abs_erro < 200.0f) {
            if (total_delta > 3) total_delta = 3;
            if (total_delta < -3) total_delta = -3;
        }
    }
    
    // Peak shaving cautious mode
    if (peak_shaving_active_) {
        if (total_delta > 1) total_delta = 1;  // Max 1 step increase near limit
        
        float margin_to_limit = peak_shave_threshold - grid_power_ctrl;
        if (margin_to_limit < (peak_shave_threshold * 0.03f)) {
            if (total_delta > 0) total_delta = 0;  // Block increases when very close
        }
    }
    
    // HIGH-DUTY EXTRA DAMPING: Above 60% duty, limit increases
    // BUT ONLY when near setpoint - when far away, speed is needed!
    if (current_duty_ > 153 && abs_erro < 200.0f && total_delta > 3) {
        total_delta = 3;  // Max 1.2% increase at high duty near SP
    }
    // ========== END SAFETY MODIFIERS ==========
    
    // Calculate new duty
    int new_duty_int = (int)current_duty_ + total_delta;
    
    // Clamp to valid range
    if (new_duty_int < g_config.pwm.min_duty) new_duty_int = g_config.pwm.min_duty;
    if (new_duty_int > g_config.pwm.max_duty) new_duty_int = g_config.pwm.max_duty;
    
    uint8_t new_duty = (uint8_t)new_duty_int;
    // ========== END PI-LIKE CONTROL ALGORITHM ==========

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

    // ========== PRO ACTIVATION LIMIT ==========
    // Without PRO activation: limit AUTO and MANUAL modes to 60% (153/255)
    // Same restriction as LITE version
    if (!g_pro_enabled && new_duty > 153) {
        static uint32_t last_limit_log = 0;
        if (millis() - last_limit_log > 30000) {
            LOGI(TAG, "PRO not activated: Limiting duty to 60%% (%d%% requested)", (new_duty * 100) / 255);
            last_limit_log = millis();
        }
        new_duty = 153;  // 60% of 255
    }
    // ========== END PRO ACTIVATION LIMIT ==========

    if (new_duty != current_duty_) {
        // Timestamp already updated at start of control loop (last_control_loop_ms_)
        current_duty_ = new_duty;
        if (block_pwm_increase) {
            LOGI(TAG, "Excess: %.0fW | Duty: %d%% (increase blocked - waiting for stable sun)", excess_power_, (current_duty_ * 100) / 255);
        } else if (slow_source) {
            LOGI(TAG, "Excess: %.0fW | Duty: %d%% (slow source, step capped)", excess_power_, (current_duty_ * 100) / 255);
        } else {
            LOGI(TAG, "Excess: %.0fW | Duty change: %d%%", excess_power_, (current_duty_ * 100) / 255);
        }
    }
    // Always apply — ensures per-channel MANUAL modes are active even when
    // global AUTO duty is stable at 0 (no solar). Without this call, per-channel
    // MANUAL overrides inside applyDutyAll() would never fire when current_duty_
    // doesn't change.
    applyDutyAll();
}

void LoadControl::syncDuty(uint8_t duty) {
    current_duty_ = duty;
}

// ============================================================================
// applyDutyAll() - Multi-channel cascade distribution (v1.2.0+)
//                 + Per-channel temperature control (v1.3.0+)
// ----------------------------------------------------------------------------
// Distributes current_duty_ across enabled channels honoring:
//   - User-configured cascade order
//   - Spillover ON/OFF thresholds with hysteresis
//   - Per-channel max_temp eviction (channel skipped from pool when too hot)
//   - Per-channel min_temp force (override duty up to min_temp_duty when too cold)
//
// Falls back to legacy single-channel behavior (channel 0 only) when:
//   - cascade_enabled = false
//   - Only one channel is enabled
//   - rated_load_w sums to zero (defensive)
//
// Per-channel temperature control runs in BOTH paths (legacy and cascade)
// so users can use min/max temp on a single channel without enabling cascade.
// ============================================================================

// Helper: resolve channel temperature sensor role to current Celsius reading.
// Returns NaN when role is empty / unknown / sensor disabled — caller treats
// NaN as "no temperature available" and skips per-channel temp logic.
static float resolveChannelTempC(const char* role) {
    if (!role || role[0] == '\0') return NAN;
    const SensorData& s = g_system_state.sensors;
    if (strcmp(role, "water")  == 0) return s.water_sensor_error  ? NAN : s.temp_water;
    if (strcmp(role, "triac")  == 0) return s.triac_sensor_error  ? NAN : s.temp_triac;
    if (strcmp(role, "env")    == 0) return s.env_sensor_error    ? NAN : s.temp_env;
    if (strcmp(role, "extra")  == 0) return s.extra_sensor_error  ? NAN : s.temp_extra;
    if (strcmp(role, "extra2") == 0) return s.extra2_sensor_error ? NAN : s.temp_extra2;
    if (strcmp(role, "extra3") == 0) return s.extra3_sensor_error ? NAN : s.temp_extra3;
    if (strcmp(role, "extra4") == 0) return s.extra4_sensor_error ? NAN : s.temp_extra4;
    if (strcmp(role, "extra5") == 0) return s.extra5_sensor_error ? NAN : s.temp_extra5;
    return NAN;
}

void LoadControl::applyDutyAll() {
    if (!pwm_driver_) return;

    const PWMConfig& cfg = g_config.pwm;

    // ===== FIX: Schedule per-channel target =====
    // Quando schedule está activo com canal específico (0..3), aplicamos APENAS ao canal alvo.
    // Outros canais ficam OFF (excepto MANUAL/BOOST que mantêm o seu duty configurado, e
    // canais com sensor de temperatura ainda respeitam protecção térmica e min_force).
    bool schedule_per_channel = (schedule_active_ && schedule_target_channel_ >= 0 && schedule_target_channel_ < 4);
    
    // Per-channel max_temp hysteresis state (latched once cut, releases below max-hys)
    static bool ch_max_cut[4] = {false,false,false,false};

    // Pre-compute "hot" mask: which channels are currently above their max_temp limit
    // (with hysteresis). Hot channels are excluded from cascade and forced to 0.
    bool ch_hot[4] = {false,false,false,false};
    for (uint8_t i = 0; i < 4; i++) {
        const PWMChannelConfig& ch = cfg.channels[i];
        if (!ch.enabled || !ch.temp_max_enabled) { ch_max_cut[i] = false; continue; }
        float t = resolveChannelTempC(ch.temp_sensor_role);
        if (isnan(t)) { ch_max_cut[i] = false; continue; }
        float hys = ch.temp_hysteresis_C > 0.0f ? ch.temp_hysteresis_C : 0.0f;
        if (ch_max_cut[i]) {
            if (t < ch.temp_max_C - hys) ch_max_cut[i] = false; // released
        } else {
            if (t >= ch.temp_max_C) ch_max_cut[i] = true;       // cut
        }
        ch_hot[i] = ch_max_cut[i];
    }

    // Distribute power across channels (cascade or legacy)
    uint8_t per_ch_duty[4] = {0,0,0,0};

    // ch0_pct: fallback reference (global duty%) used when auto_start_ch refers to a channel
    // not yet computed (or in legacy mode). Individual channel threshold uses per_ch_duty[ref].
    uint8_t ch0_pct = (current_duty_ * 100u) / 255u;

    if (schedule_per_channel) {
        // FIX: Schedule activo com canal específico — aplica só a esse canal.
        // Outros canais ficam a 0 (mode override mais à frente trata MANUAL/BOOST).
        uint8_t tgt = (uint8_t)schedule_target_channel_;
        if (cfg.channels[tgt].enabled && !ch_hot[tgt]) {
            uint8_t d = current_duty_;
            if (d > cfg.channels[tgt].max_duty) d = cfg.channels[tgt].max_duty;
            per_ch_duty[tgt] = d;
        }
        // Outros canais: per_ch_duty[i] = 0 (já inicializado)
    } else {
        // Auto-enable cascade when 2+ enabled AUTO channels exist (ignores explicit cascade_enabled flag
        // because PRO UI never sends pwm_cascade_enabled — it only sends pwm_phase_shift).
        uint8_t auto_ch_count = 0;
        for (uint8_t i = 0; i < 4; i++) {
            if (cfg.channels[i].enabled && !ch_hot[i]
                && cfg.channels[i].mode != LoadMode::OFF
                && cfg.channels[i].mode != LoadMode::BOOST
                && cfg.channels[i].mode != LoadMode::MANUAL)
                auto_ch_count++;
        }
        bool use_cascade = cfg.cascade_enabled || (auto_ch_count >= 2);
        if (!use_cascade) {
        // Legacy single-channel: only ch0 used
        per_ch_duty[0] = ch_hot[0] ? 0 : current_duty_;
        }
        else {
        // Build ordered index list of enabled, non-hot channels (sorted by .order)
        // Channels with mode=OFF are excluded from cascade; BOOST/MANUAL are handled post-cascade
        uint8_t order_idx[4] = {0,0,0,0};
        uint8_t n_enabled = 0;
        for (uint8_t pass_order = 1; pass_order <= 4; pass_order++) {
            for (uint8_t i = 0; i < 4; i++) {
                if (cfg.channels[i].enabled && !ch_hot[i] 
                    && cfg.channels[i].mode != LoadMode::OFF
                    && cfg.channels[i].mode != LoadMode::BOOST
                    && cfg.channels[i].mode != LoadMode::MANUAL
                    && cfg.channels[i].order == pass_order) {
                    order_idx[n_enabled++] = i;
                }
            }
        }
        // Channels with order==0 or duplicates: append in physical order
        for (uint8_t i = 0; i < 4 && n_enabled < 4; i++) {
            if (cfg.channels[i].mode == LoadMode::OFF || 
                cfg.channels[i].mode == LoadMode::BOOST ||
                cfg.channels[i].mode == LoadMode::MANUAL) continue;
            bool already = false;
            for (uint8_t k = 0; k < n_enabled; k++) if (order_idx[k] == i) { already = true; break; }
            if (!already && cfg.channels[i].enabled && !ch_hot[i]) order_idx[n_enabled++] = i;
        }

        if (n_enabled == 1) {
            // Only one usable: behave like legacy on that one
            per_ch_duty[order_idx[0]] = current_duty_;
        } else if (n_enabled >= 2) {
            // Compute total system capacity & target power
            float total_rated = 0.0f;
            for (uint8_t k = 0; k < n_enabled; k++) total_rated += cfg.channels[order_idx[k]].rated_load_w;
            if (total_rated > 1.0f) {
                float target_power_w = (current_duty_ / 255.0f) * total_rated;
                float remaining_w = target_power_w;

                // Hysteresis state (per-channel): persists across cycles
                static bool ch_engaged[4] = {false,false,false,false};

                // Pre-compute effective spillover fractions:
                // - spillover_on_pct = 0 defaults to 1.0 (fill completely before spilling),
                //   which gives the intuitive sequential cascade behaviour.
                // - If a downstream channel has auto_start_pct referencing this channel,
                //   lower the effective threshold to that value so the downstream channel
                //   starts receiving power exactly when the reference channel hits that %.
                //   This makes auto_start_pct the sole config needed for delayed-start cascade.
                float eff_spill_frac[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                for (uint8_t k = 0; k < n_enabled; k++) {
                    uint8_t ci = order_idx[k];
                    if (cfg.channels[ci].spillover_on_pct > 0)
                        eff_spill_frac[ci] = cfg.channels[ci].spillover_on_pct / 100.0f;
                }
                for (uint8_t k = 1; k < n_enabled; k++) {
                    uint8_t ci = order_idx[k];
                    const PWMChannelConfig& dch = cfg.channels[ci];
                    if (dch.auto_start_pct > 0 && dch.auto_start_ch < 4 && dch.auto_start_ch != ci) {
                        float needed = dch.auto_start_pct / 100.0f;
                        if (eff_spill_frac[dch.auto_start_ch] > needed)
                            eff_spill_frac[dch.auto_start_ch] = needed;
                    }
                }

                // Pre-compute virtual channel duty % for auto_start_pct checks.
                // virtual_ch_pct[i] = what duty% channel i would have if ALL target_power went to it alone.
                // This avoids the deadlock where per_ch_duty[ref] is capped at the spill threshold,
                // causing multi-level cascades (e.g. Canal 3 needs Canal 1 >= 40% but Canal 1 spills at 20%)
                // to permanently block downstream channels.
                float virtual_ch_pct[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                for (uint8_t k = 0; k < n_enabled; k++) {
                    uint8_t ci = order_idx[k];
                    float rated = cfg.channels[ci].rated_load_w;
                    if (rated > 1.0f)
                        virtual_ch_pct[ci] = (target_power_w / rated) * 100.0f;
                }

                for (uint8_t k = 0; k < n_enabled; k++) {
                    uint8_t i = order_idx[k];
                    const PWMChannelConfig& ch = cfg.channels[i];
                    if (remaining_w <= 0.5f) { ch_engaged[i] = false; continue; }

                    // auto_start_pct: use virtual_ch_pct (target/rated * 100%) instead of per_ch_duty[ref].
                    // virtual_ch_pct is not affected by eff_spill_frac capping, so Canal 3 with
                    // auto_start_pct=40% correctly activates when target >= 40% of Canal 1's rated load,
                    // even though Canal 1's per_ch_duty is capped at 20% by Canal 2's auto_start_pct.
                    if (ch.auto_start_pct > 0) {
                        uint8_t ref = (ch.auto_start_ch < 4 && ch.auto_start_ch != i) ? ch.auto_start_ch : 0xFF;
                        float ref_pct_f = (ref < 4) ? virtual_ch_pct[ref] : (float)ch0_pct;
                        if (ref_pct_f < (float)ch.auto_start_pct) {
                            ch_engaged[i] = false;
                            continue;
                        }
                    }

                    float on_pct  = eff_spill_frac[i];  // use pre-computed effective threshold
                    float off_pct = ch.spillover_off_pct / 100.0f;
                    if (off_pct >= on_pct) off_pct = on_pct > 0.1f ? on_pct - 0.1f : 0.0f;

                    float spill_power = ch.rated_load_w * on_pct;
                    float ch_power_w = remaining_w;
                    bool spillover_active = (k + 1 < n_enabled) && (remaining_w > spill_power);

                    if (spillover_active) {
                        ch_power_w = spill_power;
                        ch_engaged[i] = true;
                    } else {
                        ch_engaged[i] = (ch_power_w > ch.rated_load_w * off_pct);
                    }

                    float duty_f = (ch.rated_load_w > 1.0f) ? (ch_power_w / ch.rated_load_w) * 255.0f : 0.0f;
                    if (duty_f < 0.0f) duty_f = 0.0f;
                    if (duty_f > ch.max_duty) duty_f = ch.max_duty;
                    per_ch_duty[i] = (uint8_t)(duty_f + 0.5f);

                    remaining_w -= ch_power_w;
                }

                // Second pass: redistribute remaining power to already-engaged channels
                // in priority order (order=1 first = Canal 1). Handles the case where the
                // last channel saturates at 100% but remaining_w > 0 (excess solar).
                // Gate: ch_engaged[i] must be true from the 1st pass — this ensures cloud
                // safety: when target drops, ch_engaged becomes false in 1st pass and the
                // 2nd pass automatically skips that channel (no extra logic needed).
                if (remaining_w > 0.5f) {
                    for (uint8_t k = 0; k < n_enabled; k++) {
                        uint8_t i = order_idx[k];
                        if (!ch_engaged[i]) continue;
                        if (remaining_w <= 0.5f) break;
                        const PWMChannelConfig& ch2 = cfg.channels[i];
                        if (ch2.rated_load_w < 1.0f) continue;
                        float headroom_w = ((float)(ch2.max_duty - per_ch_duty[i]) / 255.0f) * ch2.rated_load_w;
                        if (headroom_w <= 0.5f) continue;
                        float extra_w = (remaining_w < headroom_w) ? remaining_w : headroom_w;
                        uint8_t add = (uint8_t)((extra_w / ch2.rated_load_w) * 255.0f + 0.5f);
                        per_ch_duty[i] += add;
                        if (per_ch_duty[i] > ch2.max_duty) per_ch_duty[i] = ch2.max_duty;
                        remaining_w -= extra_w;
                    }
                }
            } else {
                // Defensive: no rated_load → fallback to first ordered
                per_ch_duty[order_idx[0]] = current_duty_;
            }
        }
        // else n_enabled == 0: all hot or none enabled → all stay 0
        } // end use_cascade
    }

    // ===== Per-channel mode override (v1.4.0+) =====
    // Applied AFTER cascade computation, BEFORE temperature post-processing.
    // OFF  → force 0 (excluded from cascade, but explicit zero here too)
    // MANUAL → force manual_duty (independent of solar/cascade)
    // BOOST → force max_duty (overrides everything except thermal cutoff)
    // AUTO → already handled by cascade; auto_start_pct respected above
    // SCHEDULE: se schedule activo E aquecendo, bloqueia modo override (schedule manda).
    //           Se schedule ativo MAS parado por Tmax (heating=false), liberta canal para AUTO usar excedente.
    for (uint8_t i = 0; i < 4; i++) {
        if (!cfg.channels[i].enabled) continue;
        if (ch_hot[i]) continue;  // thermal protection always wins
        if (schedule_per_channel && schedule_heating_ && i == (uint8_t)schedule_target_channel_) continue; // schedule actively heating overrides mode
        switch (cfg.channels[i].mode) {
            case LoadMode::OFF:
                // During global boost, OFF channels still receive boost duty
                per_ch_duty[i] = g_system_state.boost_active ? current_duty_ : 0;
                break;
            case LoadMode::MANUAL: {
                uint8_t md = cfg.channels[i].manual_duty;
                if (md > cfg.channels[i].max_duty) md = cfg.channels[i].max_duty;
                per_ch_duty[i] = md;
                break;
            }
            case LoadMode::BOOST: {
                // Start boost timer if not already running
                if (g_system_state.ch_boost_started_ms[i] == 0)
                    g_system_state.ch_boost_started_ms[i] = millis();
                // Check timer expiry
                if (cfg.channels[i].boost_duration_min > 0 && g_system_state.ch_boost_started_ms[i] > 0) {
                    uint32_t elapsed_ms = millis() - g_system_state.ch_boost_started_ms[i];
                    if (elapsed_ms >= (uint32_t)cfg.channels[i].boost_duration_min * 60000u) {
                        LoadMode revert = g_system_state.ch_boost_prev_mode[i];
                        LOGI(TAG, "CH%d BOOST expired after %d min — reverting to mode %d", i, cfg.channels[i].boost_duration_min, (int)revert);
                        g_config.pwm.channels[i].mode = revert;
                        g_system_state.ch_boost_started_ms[i] = 0;
                        g_system_state.config_dirty = true;
                        g_system_state.config_dirty_time = millis();
                        // Apply the reverted mode immediately this cycle
                        switch (revert) {
                            case LoadMode::OFF:    per_ch_duty[i] = 0; break;
                            case LoadMode::MANUAL: per_ch_duty[i] = cfg.channels[i].manual_duty; break;
                            default:               per_ch_duty[i] = current_duty_; break; // AUTO
                        }
                        break;
                    }
                }
                per_ch_duty[i] = cfg.channels[i].boost_duty;
                break;
            }
            default: // AUTO — cascade already set per_ch_duty[i]
                // Clear boost timer when mode is not BOOST
                if (g_system_state.ch_boost_started_ms[i] != 0)
                    g_system_state.ch_boost_started_ms[i] = 0;
                break;
        }
    }
    // ===== End per-channel mode override =====

    // Per-channel min_temp force (post-process): runs in BOTH legacy and cascade.
    // Hysteresis state for min temp (latched once forced, releases above min+hys)
    // FIX (build 17+): modo global OFF desliga TUDO, incluindo a segurança de
    // temperatura mínima por canal. Antes, o min_temp forçava o aquecimento mesmo
    // com o sistema em OFF (sintoma: "em OFF, chegou à temp mínima e aqueceu a 100%").
    bool global_off = (g_config.pwm.mode == LoadMode::OFF);
    static bool ch_min_force[4] = {false,false,false,false};
    for (uint8_t i = 0; i < 4; i++) {
        const PWMChannelConfig& ch = cfg.channels[i];
        if (!ch.enabled || !ch.temp_min_enabled || global_off) { ch_min_force[i] = false; continue; }
        if (ch_hot[i]) { ch_min_force[i] = false; continue; } // safety > min force
        float t = resolveChannelTempC(ch.temp_sensor_role);
        if (isnan(t)) { ch_min_force[i] = false; continue; }
        float hys = ch.temp_hysteresis_C > 0.0f ? ch.temp_hysteresis_C : 0.0f;
        if (ch_min_force[i]) {
            if (t > ch.temp_min_C + hys) ch_min_force[i] = false;
        } else {
            if (t < ch.temp_min_C) ch_min_force[i] = true;
        }
        if (ch_min_force[i]) {
            uint8_t min_d = ch.temp_min_duty;
            if (min_d > ch.max_duty) min_d = ch.max_duty;
            if (per_ch_duty[i] < min_d) per_ch_duty[i] = min_d;
        }
    }

    // v1.3.0 — Bandas de Temperatura AUTO/MANUAL (envelope tipo termóstato).
    // Ambas comportam-se da mesma forma: t<min → força max_duty, t>max → força 0.
    // Hysteresis usa temp_hysteresis_C para evitar oscilação.
    // MANUAL tem precedência se ambas activas no mesmo canal.
    // NOTA: bandas por canal NÃO sobrescrevem agendamentos ativos (schedule tem prioridade).
    // NOTA: quando schedule liberta canal para AUTO (use_auto_on_tmax), a banda NÃO
    //   força duty — o cascade/AUTO controla com base no excedente solar real.
    static bool ch_band_on[4]  = {false,false,false,false}; // estado latched (within band)
    for (uint8_t i = 0; i < 4; i++) {
        const PWMChannelConfig& ch = cfg.channels[i];
        if (!ch.enabled) { ch_band_on[i] = false; continue; }
        if (ch_hot[i])   { ch_band_on[i] = false; continue; } // safety > band
        // FIX: Schedule ATIVAMENTE aquecendo tem precedência sobre banda por canal.
        // Se schedule está ativo MAS parado por Tmax (heating=false) E use_auto_on_tmax=true:
        //   não aplica banda — deixa cascade/AUTO usar excedente solar.
        // Excepção: cutoff térmico (temp >= bmax) força 0 SEMPRE — protecção de equipamento.
        bool is_schedule_heating = schedule_heating_ &&
                                    (schedule_target_channel_ < 0 || (uint8_t)schedule_target_channel_ == i);

        // Banda só atua no modo estipulado: manual_band → MANUAL, auto_band → AUTO
        // FIX (build 17+): modo global OFF desliga TUDO, incluindo bandas por canal.
        bool use_band = false;
        float bmin = 0.0f, bmax = 0.0f;
        if (!global_off && ch.manual_band_enabled && ch.mode == LoadMode::MANUAL) {
            use_band = true;
            bmin = ch.manual_band_min_C;
            bmax = ch.manual_band_max_C;
        } else if (!global_off && ch.auto_band_enabled && ch.mode == LoadMode::AUTO) {
            use_band = true;
            bmin = ch.auto_band_min_C;
            bmax = ch.auto_band_max_C;
        }
        if (!use_band) { ch_band_on[i] = false; continue; }

        float t = resolveChannelTempC(ch.temp_sensor_role);
        if (isnan(t)) { ch_band_on[i] = false; continue; }

        // Sanitize range
        if (bmax < bmin) { float tmp = bmax; bmax = bmin; bmin = tmp; }

        // Latch de termóstato puro — sem histerese extra.
        // A histerese inerente É a diferença entre bmin e bmax (ex: 35°C e 50°C).
        // Liga quando t < bmin; desliga quando t >= bmax; entre os dois mantém estado anterior.
        if (ch_band_on[i]) {
            if (t >= bmax) ch_band_on[i] = false;   // atingiu máximo → desliga
        } else {
            if (t < bmin) ch_band_on[i] = true;     // desceu abaixo do mínimo → liga
        }

        // Aplicar termóstato:
        // - Cutoff (t >= bmax): força 0 SEMPRE — segurança de equipamento sobrepõe tudo
        // - ON (ch_band_on): força max_duty (aquecer até atingir bmax)
        // - OFF (!ch_band_on): força 0 apenas se temp_min não estiver a forçar aquecimento
        //   (temp_min tem prioridade sobre banda OFF — garantia de segurança mínima)
        // - Schedule ATIVAMENTE aquecendo: bloqueia banda completamente
        // - Schedule parado por Tmax com use_auto_on_tmax=true: NÃO aplica banda;
        //   deixa o cascade/AUTO usar excedente solar real (cutoff bmax mantém-se).
        bool schedule_released_for_auto = schedule_active_ && !schedule_heating_ &&
            (schedule_target_channel_ < 0 || (uint8_t)schedule_target_channel_ == i);

        if (t >= bmax) {
            per_ch_duty[i] = 0;                         // cutoff térmico — sobrepõe tudo
        } else if (!is_schedule_heating && !schedule_released_for_auto) {
            if (ch_band_on[i]) {
                per_ch_duty[i] = ch.max_duty;           // ON: aquece ao máximo
            } else if (!ch_min_force[i]) {
                per_ch_duty[i] = 0;                     // OFF: para (mas não anula temp_min)
            }
            // ch_min_force[i]=true: temp_min já definiu piso — banda OFF não interfere
        }
        // Se schedule aquecendo e t < bmax: schedule controla o duty (já definido antes)
        // Se schedule_released_for_auto: cascade/AUTO controla o duty com base no excedente solar
    }

    // Write all 4 channels
    for (uint8_t i = 0; i < 4; i++) {
        pwm_driver_->setDuty(i, per_ch_duty[i]);
        g_system_state.ch_duty[i] = per_ch_duty[i];  // Update global state for HTTP server
    }
}

// Removed setSchedules as we now pass it directly to processSchedules

bool LoadControl::processSchedules(const ScheduleConfig schedules[4], const struct tm& timeinfo, float temp_sensor_val) {
    bool active = false;
    uint8_t target_duty = 0;
    int8_t active_channel_id = -1; // -1 = nenhum schedule activo. 0..3 = canal específico
    bool allow_auto_on_tmax = false; // Se schedule atingiu Tmax e permite AUTO
    
    // Histerese de 0.5°C para evitar oscilação no temp_max
    static bool sched_paused_by_tmax[4] = {false, false, false, false};

    // Check OFF mode here too, just in case called separately
    if (g_config.pwm.mode == LoadMode::OFF) {
        schedule_active_ = false;
        schedule_target_channel_ = -1;
        g_system_state.schedule_active = false;
        // Reset todos os flags de histerese
        for (int i = 0; i < 4; i++) sched_paused_by_tmax[i] = false;
        return false;
    }

    for (int i=0; i<4; i++) {
        // Without PRO, only schedule 0 is allowed
        if (!g_pro_enabled && i > 0) continue;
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
            // Check if this schedule uses temp sensor
            bool sensor_ok = !g_system_state.sensors.water_sensor_error && 
                             temp_sensor_val > -50.0f && temp_sensor_val < 150.0f;
            
            active_channel_id = (int8_t)(sched.channel_id < 4 ? sched.channel_id : 0); // Capturar canal alvo (clamp 0..3)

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

    // Update state variables
    bool old_schedule_active = schedule_active_;  // Guardar estado anterior para detectar mudanças
    bool old_schedule_heating = schedule_heating_; // Estado anterior do aquecimento (deteta transição para "liberto para AUTO")
    schedule_active_ = active;
    // schedule_heating_: true se aquecendo OU se parado mas NÃO permite AUTO
    // - duty > 0 → heating = true (aquecendo)
    // - duty = 0 E allow_auto_on_tmax = false → heating = true (bloqueado)
    // - duty = 0 E allow_auto_on_tmax = true → heating = false (liberta para AUTO)
    schedule_heating_ = active && (target_duty > 0 || !allow_auto_on_tmax);
    schedule_target_channel_ = active_channel_id;
    schedule_target_duty_ = target_duty;
    g_system_state.schedule_active = active;

    // Clear sensor fail flag if no schedule active
    if (!active) {
        g_system_state.schedule_sensor_fail = false;
    }

    // State change logging
    if (active != old_schedule_active) {
        LOGI(TAG, "Schedule state changed: %s", active ? "ACTIVE" : "INACTIVE");

        // If schedule becomes inactive, re-evaluate AUTO mode
        if (!active && g_config.pwm.mode == LoadMode::AUTO) {
            LOGI(TAG, "Re-evaluating AUTO mode after schedule ended.");
            if (pwm_driver_ != nullptr) {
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

    if (active) {
        // Apply Global Import Limit Check (peak shaving handled below)
        // FIX: Persistir canal-alvo do schedule activo para applyDutyAll() saber se aplica global ou só num canal
        schedule_target_channel_ = active_channel_id; // 0..3 = canal específico
        schedule_target_duty_ = target_duty;
        
        // ========== SCHEDULE PEAK SHAVING INTEGRATION ==========
        // If peak shaving is active, don't allow schedule to increase duty
        // This ensures electrical safety takes priority over schedules
        //
        // Liberto para AUTO (T >= temp_max E use_auto_on_tmax): NÃO forçar
        // current_duty_ = 0 em cada tick — isso anularia o duty calculado pelo
        // AUTO com base no excedente solar. Só corta na transição (1º tick da
        // pausa); nos ticks seguintes o update()/AUTO controla o duty.
        bool released_for_auto = (target_duty == 0) && allow_auto_on_tmax && !schedule_heating_;
        bool just_released = released_for_auto && old_schedule_heating;
        
        if (peak_shaving_active_ && target_duty > current_duty_) {
            // Peak shaving is limiting - don't increase
            static uint32_t last_sched_ps_log = 0;
            if (millis() - last_sched_ps_log > 5000) {
                LOGI(TAG, "Schedule: Peak shaving active. Cannot increase to %d%% (current %d%%)", 
                     (target_duty * 100) / 255, (current_duty_ * 100) / 255);
                last_sched_ps_log = millis();
            }
            // Keep current_duty_ as is - don't change PWM
        } else if (released_for_auto && !just_released) {
            // Canal liberto para AUTO: não mexer no duty — o excedente é gerido pelo AUTO
        } else if (current_duty_ != target_duty) {
             current_duty_ = target_duty;
             applyDutyAll(); // Aplica ao canal alvo (ou cascade se schedule_target_channel_ == -1)
             LOGI(TAG, "Schedule Active. Canal %d duty set to %d%%", active_channel_id + 1, (target_duty * 100) / 255);
        }
        // ========== END SCHEDULE PEAK SHAVING INTEGRATION ==========
    } else {
        // Schedule terminou — limpar canal alvo
        schedule_target_channel_ = -1;
        schedule_target_duty_ = 0;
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
    applyDutyAll();
    LOGI(TAG, "PWM adjusted to %d%%", (current_duty_ * 100) / 255);
}
