#include "core/energy_history.h"
#include "logger.h"
#include <nvs_flash.h>
#include <nvs.h>

#define TAG "ENERGY"

// Static members
uint32_t EnergyHistory::last_accumulate_ms_ = 0;
bool EnergyHistory::initialized_ = false;

void EnergyHistory::init() {
    // Initialize temp_water_history to -1 (no data sentinel)
    for (uint16_t i = 0; i < POWER_HISTORY_SLOTS; i++) {
        g_system_state.temp_water_history[i] = -1.0f;
    }
    loadFromNVS();
    last_accumulate_ms_ = millis();
    initialized_ = true;
    LOGI(TAG, "Energy history initialized. Today: %.1f Wh", g_system_state.energy_today_wh);
}

void EnergyHistory::accumulate(float load_power_w) {
    if (!initialized_) return;
    // Não acumular energia quando termostato detectado como aberto
    if (g_system_state.thermostat_open) return;
    
    uint32_t now = millis();
    uint32_t elapsed_ms = now - last_accumulate_ms_;
    last_accumulate_ms_ = now;
    
    // Guard against large jumps (>10s = reboot or lag)
    if (elapsed_ms > 10000) elapsed_ms = 0;
    
    if (load_power_w > 0.0f && elapsed_ms > 0) {
        // energy (Wh) = power (W) * time (h)
        float energy_wh = load_power_w * (elapsed_ms / 3600000.0f);
        g_system_state.energy_accumulator_wh += energy_wh;
        g_system_state.energy_today_wh += energy_wh;
    }
    
    // Save to NVS every hour (3600000ms)
    if (now - g_system_state.last_energy_save_ms > 3600000) {
        saveToNVS();
        g_system_state.last_energy_save_ms = now;
    }
}

void EnergyHistory::checkTimeTransitions(const struct tm& timeinfo) {
    if (!initialized_) return;
    
    uint8_t current_hour = timeinfo.tm_hour;
    uint8_t current_day = timeinfo.tm_mday;
    
    // Hour transition: store hourly accumulator and reset
    if (g_system_state.last_hour != 255 && current_hour != g_system_state.last_hour) {
        // Store accumulated Wh for the previous hour
        g_system_state.hourly_energy_wh[g_system_state.hourly_index] = g_system_state.energy_accumulator_wh;
        g_system_state.hourly_index = (g_system_state.hourly_index + 1) % ENERGY_HOURLY_SLOTS;
        if (g_system_state.hourly_index == 0) g_system_state.hourly_filled = true;
        
        LOGI(TAG, "Hour %d->%d: %.1f Wh diverted. Today total: %.1f Wh (%.2f kWh)",
             g_system_state.last_hour, current_hour,
             g_system_state.energy_accumulator_wh,
             g_system_state.energy_today_wh,
             g_system_state.energy_today_wh / 1000.0f);
        
        g_system_state.energy_accumulator_wh = 0.0f;
        
        // Save after each hour transition
        saveToNVS();
        g_system_state.last_energy_save_ms = millis();
    }
    g_system_state.last_hour = current_hour;
    
    // Day transition: store daily total and reset
    if (g_system_state.last_day != 255 && current_day != g_system_state.last_day) {
        // Store today's total in daily ring buffer
        g_system_state.daily_energy_wh[g_system_state.daily_index] = g_system_state.energy_today_wh;
        g_system_state.daily_index = (g_system_state.daily_index + 1) % ENERGY_DAILY_SLOTS;
        if (g_system_state.daily_index == 0) g_system_state.daily_filled = true;
        
        LOGI(TAG, "Day %d->%d: Total %.1f Wh (%.2f kWh) diverted",
             g_system_state.last_day, current_day,
             g_system_state.energy_today_wh,
             g_system_state.energy_today_wh / 1000.0f);
        
        g_system_state.energy_today_wh = 0.0f;
        
        saveToNVS();
    }
    g_system_state.last_day = current_day;
}

void EnergyHistory::recordPower(float load_power_w, float pv_w, float grid_w,
                                float temp_water_c, const float* ch_powers_w) {
    if (!initialized_) return;
    uint32_t now = millis();
    if (g_system_state.last_power_record_ms > 0 &&
        (now - g_system_state.last_power_record_ms) < 900000UL) return;  // 15min
    g_system_state.last_power_record_ms = now;
    // Não gravar slot quando termostato detectado como aberto (dados seriam errados)
    if (g_system_state.thermostat_open) return;
    uint8_t idx = g_system_state.power_history_index;
    g_system_state.power_history[idx]       = load_power_w;
    g_system_state.pv_history[idx]          = pv_w;
    g_system_state.grid_history[idx]        = grid_w;
    g_system_state.temp_water_history[idx]  = temp_water_c;
    for (uint8_t c = 0; c < 4; c++) {
        g_system_state.power_history_ch[c][idx] = ch_powers_w ? ch_powers_w[c] : 0.0f;
    }
    g_system_state.power_history_index = (idx + 1) % POWER_HISTORY_SLOTS;
    if (g_system_state.power_history_index == 0) g_system_state.power_history_filled = true;
}

void EnergyHistory::recordSoc(float soc_pct) {
    if (!initialized_) return;
    if (soc_pct <= 0.0f || soc_pct > 100.0f) return;  // 0 = no battery configured
    uint32_t now = millis();
    // Intervalo mínimo de 30 minutos entre amostras
    if (g_system_state.last_soc_record_ms > 0 &&
        (now - g_system_state.last_soc_record_ms) < 1800000UL) return;
    g_system_state.last_soc_record_ms = now;
    g_system_state.soc_history[g_system_state.soc_history_index] = soc_pct;
    g_system_state.soc_history_index = (g_system_state.soc_history_index + 1) % SOC_HISTORY_SLOTS;
    if (g_system_state.soc_history_index == 0) g_system_state.soc_history_filled = true;
    LOGI(TAG, "SOC history: %.1f%% recorded (slot %d)", soc_pct, g_system_state.soc_history_index);
    saveToNVS();  // Persist SOC history so it survives reboots
}

void EnergyHistory::saveToNVS() {
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_ENERGY_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        LOGE(TAG, "NVS open failed: %s", esp_err_to_name(err));
        return;
    }
    
    // Save current accumulators
    nvs_set_blob(handle, "accum_wh", &g_system_state.energy_accumulator_wh, sizeof(float));
    nvs_set_blob(handle, "today_wh", &g_system_state.energy_today_wh, sizeof(float));
    
    // Save hourly ring buffer
    nvs_set_blob(handle, "hourly", g_system_state.hourly_energy_wh, sizeof(g_system_state.hourly_energy_wh));
    nvs_set_u8(handle, "h_idx", g_system_state.hourly_index);
    nvs_set_u8(handle, "h_filled", g_system_state.hourly_filled ? 1 : 0);
    
    // Save daily ring buffer
    nvs_set_blob(handle, "daily", g_system_state.daily_energy_wh, sizeof(g_system_state.daily_energy_wh));
    nvs_set_u8(handle, "d_idx", g_system_state.daily_index);
    nvs_set_u8(handle, "d_filled", g_system_state.daily_filled ? 1 : 0);
    
    // Save time trackers
    nvs_set_u8(handle, "last_hour", g_system_state.last_hour);
    nvs_set_u8(handle, "last_day", g_system_state.last_day);
    
    // Save SOC history (48 samples × 30min = 24h)
    nvs_set_blob(handle, "soc_hist", g_system_state.soc_history, sizeof(g_system_state.soc_history));
    nvs_set_u8(handle, "soc_idx", g_system_state.soc_history_index);
    nvs_set_u8(handle, "soc_filled", g_system_state.soc_history_filled ? 1 : 0);
    
    nvs_commit(handle);
    nvs_close(handle);
    
    LOGI(TAG, "NVS saved. Today: %.1f Wh, Hour accum: %.1f Wh", 
         g_system_state.energy_today_wh, g_system_state.energy_accumulator_wh);
}

void EnergyHistory::loadFromNVS() {
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_ENERGY_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        LOGI(TAG, "No saved energy history (first boot)");
        return;
    }
    
    size_t len;
    
    len = sizeof(float);
    nvs_get_blob(handle, "accum_wh", &g_system_state.energy_accumulator_wh, &len);
    
    len = sizeof(float);
    nvs_get_blob(handle, "today_wh", &g_system_state.energy_today_wh, &len);
    
    len = sizeof(g_system_state.hourly_energy_wh);
    nvs_get_blob(handle, "hourly", g_system_state.hourly_energy_wh, &len);
    nvs_get_u8(handle, "h_idx", &g_system_state.hourly_index);
    uint8_t h_filled = 0;
    nvs_get_u8(handle, "h_filled", &h_filled);
    g_system_state.hourly_filled = (h_filled != 0);
    
    len = sizeof(g_system_state.daily_energy_wh);
    nvs_get_blob(handle, "daily", g_system_state.daily_energy_wh, &len);
    nvs_get_u8(handle, "d_idx", &g_system_state.daily_index);
    uint8_t d_filled = 0;
    nvs_get_u8(handle, "d_filled", &d_filled);
    g_system_state.daily_filled = (d_filled != 0);
    
    nvs_get_u8(handle, "last_hour", &g_system_state.last_hour);
    nvs_get_u8(handle, "last_day", &g_system_state.last_day);
    
    // Load SOC history
    size_t soc_len = sizeof(g_system_state.soc_history);
    if (nvs_get_blob(handle, "soc_hist", g_system_state.soc_history, &soc_len) == ESP_OK) {
        nvs_get_u8(handle, "soc_idx", &g_system_state.soc_history_index);
        uint8_t soc_f = 0;
        nvs_get_u8(handle, "soc_filled", &soc_f);
        g_system_state.soc_history_filled = (soc_f != 0);
    }
    
    nvs_close(handle);
    
    LOGI(TAG, "NVS loaded. Today: %.1f Wh, Hourly[%d], Daily[%d], SOC[%d]",
         g_system_state.energy_today_wh, g_system_state.hourly_index, g_system_state.daily_index, g_system_state.soc_history_index);
}
