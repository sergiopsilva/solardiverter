#ifndef NVS_CONFIG_H
#define NVS_CONFIG_H

#include <nvs_flash.h>
#include <nvs.h>
#include "config.h"

/**
 * @file nvs_config.h
 * @brief NVS (Non-Volatile Storage) manager para configurações críticas
 * 
 * NVS oferece escrita ATÓMICA - se houver falha de energia durante
 * a escrita, o valor anterior é preservado. Muito mais seguro que SPIFFS.
 * 
 * Guardamos configs críticas em NVS e mantemos SPIFFS como backup.
 */

// Namespace para as nossas configs (max 15 chars)
#define NVS_NAMESPACE "solar_cfg"

// Versão do schema NVS (incrementar se estrutura mudar)
#define NVS_SCHEMA_VERSION 1

class NVSConfig {
public:
    /**
     * Inicializa NVS. Deve ser chamado antes de qualquer operação.
     * @return true se inicialização bem sucedida
     */
    static bool init() {
        // Inicializar NVS flash
        esp_err_t err = nvs_flash_init();
        if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
            // NVS partition was truncated and needs to be erased
            Serial.println("[NVS] Erasing NVS partition...");
            ESP_ERROR_CHECK(nvs_flash_erase());
            err = nvs_flash_init();
        }
        
        if (err != ESP_OK) {
            Serial.printf("[NVS] Init failed: %s\n", esp_err_to_name(err));
            return false;
        }
        
        Serial.println("[NVS] Initialized successfully");
        initialized_ = true;
        return true;
    }

    /**
     * Guarda configurações críticas em NVS
     * @param config Estrutura de configuração
     * @return true se guardado com sucesso
     */
    static bool saveCritical(const SystemConfig& config) {
        if (!initialized_) {
            Serial.println("[NVS] Not initialized!");
            return false;
        }

        nvs_handle_t handle;
        esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
        if (err != ESP_OK) {
            Serial.printf("[NVS] Open failed: %s\n", esp_err_to_name(err));
            return false;
        }

        bool success = true;
        
        // Schema version
        success &= setU8(handle, "schema_ver", NVS_SCHEMA_VERSION);
        
        // === WiFi (crítico) ===
        success &= setStr(handle, "wifi_ssid", config.wifi.ssid);
        success &= setStr(handle, "wifi_pass", config.wifi.password);
        success &= setStr(handle, "wifi_ssid2", config.wifi.ssid_backup);
        success &= setStr(handle, "wifi_pass2", config.wifi.password_backup);
        success &= setU8(handle, "wifi_dhcp", config.wifi.dhcp ? 1 : 0);
        success &= setStr(handle, "wifi_ip", config.wifi.static_ip);
        success &= setStr(handle, "wifi_gw", config.wifi.gateway);
        success &= setStr(handle, "wifi_sub", config.wifi.subnet);
        
        // === MQTT (crítico) ===
        success &= setStr(handle, "mqtt_broker", config.mqtt.broker);
        success &= setU16(handle, "mqtt_port", config.mqtt.port);
        success &= setStr(handle, "mqtt_user", config.mqtt.username);
        success &= setStr(handle, "mqtt_pass", config.mqtt.password);
        success &= setU8(handle, "mqtt_en", config.mqtt.enabled ? 1 : 0);
        
        // === PWM Mode (crítico) ===
        success &= setU8(handle, "pwm_mode", static_cast<uint8_t>(config.pwm.mode));
        success &= setU8(handle, "pwm_duty", config.pwm.manual_duty);
        success &= setU8(handle, "pwm_max", config.pwm.max_duty);
        success &= setFloat(handle, "pwm_rated", config.pwm.rated_load_w);
        success &= setFloat(handle, "ch0_rated", config.pwm.channels[0].rated_load_w);
        success &= setFloat(handle, "ch1_rated", config.pwm.channels[1].rated_load_w);
        success &= setFloat(handle, "ch2_rated", config.pwm.channels[2].rated_load_w);
        success &= setFloat(handle, "ch3_rated", config.pwm.channels[3].rated_load_w);
        success &= setFloat(handle, "pwm_maxgrid", config.pwm.max_grid_power_w);
        
        // === Thresholds (crítico) ===
        success &= setFloat(handle, "excess_thr", config.excess_power_threshold_w);
        success &= setFloat(handle, "hysteresis", config.hysteresis_w);
        success &= setFloat(handle, "min_soc", config.min_battery_soc);
        
        // === Battery Priority ===
        success &= setU8(handle, "batt_prio", config.battery_priority_mode ? 1 : 0);
        success &= setFloat(handle, "batt_dis_thr", config.battery_discharge_threshold_w);
        
        // === Temperature Settings ===
        success &= setU8(handle, "min_temp_en", config.min_temp_enabled ? 1 : 0);
        success &= setFloat(handle, "min_temp_w", config.min_temp_water);
        success &= setFloat(handle, "min_temp_hys", config.min_temp_hysteresis);
        success &= setU8(handle, "min_temp_pwm", config.min_temp_pwm);
        success &= setU8(handle, "min_temp_ovr", config.min_temp_override_all ? 1 : 0);
        
        // === Temp Band AUTO ===
        success &= setU8(handle, "atb_en", config.auto_temp_band_enabled ? 1 : 0);
        success &= setFloat(handle, "atb_min", config.auto_temp_min);
        success &= setFloat(handle, "atb_max", config.auto_temp_max);
        
        // === Temp Band MANUAL ===
        success &= setU8(handle, "mtb_en", config.manual_temp_band_enabled ? 1 : 0);
        success &= setFloat(handle, "mtb_min", config.manual_temp_min);
        success &= setFloat(handle, "mtb_max", config.manual_temp_max);
        
        // === Source Type (crítico para reinicialização) ===
        success &= setStr(handle, "src_type", config.source.type);
        success &= setStr(handle, "src_ip", config.source.ip);
        success &= setU16(handle, "src_port", config.source.port);
        success &= setU8(handle, "src_mbid", config.source.modbus_id);
        success &= setStr(handle, "src_profile", config.source.profile_id);
        
        // === Device Name ===
        success &= setStr(handle, "dev_name", config.device_name);
        
        // === Auth ===
        success &= setU8(handle, "auth_en", config.auth.enabled ? 1 : 0);
        success &= setStr(handle, "auth_user", config.auth.username);
        success &= setStr(handle, "auth_pass", config.auth.password);
        
        // === Sensors (survive SPIFFS reflash) ===
        success &= setStr(handle, "s_water", config.sensors.water_id);
        success &= setStr(handle, "s_triac", config.sensors.triac_id);
        success &= setStr(handle, "s_env", config.sensors.env_id);
        success &= setStr(handle, "s_env_name", config.sensors.env_name);
        success &= setStr(handle, "s_extra1", config.sensors.extra_id);
        success &= setStr(handle, "s_extra1_n", config.sensors.extra_name);
        success &= setStr(handle, "s_extra2", config.sensors.extra2_id);
        success &= setStr(handle, "s_extra2_n", config.sensors.extra2_name);
        success &= setStr(handle, "s_extra3", config.sensors.extra3_id);
        success &= setStr(handle, "s_extra3_n", config.sensors.extra3_name);
        success &= setStr(handle, "s_extra4", config.sensors.extra4_id);
        success &= setStr(handle, "s_extra4_n", config.sensors.extra4_name);
        success &= setStr(handle, "s_extra5", config.sensors.extra5_id);
        success &= setStr(handle, "s_extra5_n", config.sensors.extra5_name);
        success &= setFloat(handle, "triac_max", config.sensors.triac_max_temp);
        
        // Commit all changes
        if (success) {
            err = nvs_commit(handle);
            if (err != ESP_OK) {
                Serial.printf("[NVS] Commit failed: %s\n", esp_err_to_name(err));
                success = false;
            }
        }
        
        nvs_close(handle);
        
        if (success) {
            Serial.println("[NVS] Critical config saved successfully");
        } else {
            Serial.println("[NVS] Some values failed to save");
        }
        
        return success;
    }

    /**
     * Carrega configurações críticas de NVS
     * @param config Estrutura de configuração a preencher
     * @return true se carregado com sucesso
     */
    static bool loadCritical(SystemConfig& config) {
        if (!initialized_) {
            Serial.println("[NVS] Not initialized!");
            return false;
        }

        nvs_handle_t handle;
        esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
        if (err != ESP_OK) {
            Serial.printf("[NVS] Open for read failed: %s\n", esp_err_to_name(err));
            return false;
        }

        // Check schema version
        uint8_t schema = 0;
        getU8(handle, "schema_ver", schema);
        if (schema == 0) {
            Serial.println("[NVS] No saved config found (first boot or erased)");
            nvs_close(handle);
            return false;
        }
        if (schema != NVS_SCHEMA_VERSION) {
            Serial.printf("[NVS] Schema mismatch: saved=%d, current=%d\n", schema, NVS_SCHEMA_VERSION);
            // Could add migration logic here in future
        }

        // === WiFi ===
        getStr(handle, "wifi_ssid", config.wifi.ssid, sizeof(config.wifi.ssid));
        getStr(handle, "wifi_pass", config.wifi.password, sizeof(config.wifi.password));
        getStr(handle, "wifi_ssid2", config.wifi.ssid_backup, sizeof(config.wifi.ssid_backup));
        getStr(handle, "wifi_pass2", config.wifi.password_backup, sizeof(config.wifi.password_backup));
        uint8_t dhcp = 1;
        getU8(handle, "wifi_dhcp", dhcp);
        config.wifi.dhcp = (dhcp != 0);
        getStr(handle, "wifi_ip", config.wifi.static_ip, sizeof(config.wifi.static_ip));
        getStr(handle, "wifi_gw", config.wifi.gateway, sizeof(config.wifi.gateway));
        getStr(handle, "wifi_sub", config.wifi.subnet, sizeof(config.wifi.subnet));
        
        // === MQTT ===
        getStr(handle, "mqtt_broker", config.mqtt.broker, sizeof(config.mqtt.broker));
        getU16(handle, "mqtt_port", config.mqtt.port);
        getStr(handle, "mqtt_user", config.mqtt.username, sizeof(config.mqtt.username));
        getStr(handle, "mqtt_pass", config.mqtt.password, sizeof(config.mqtt.password));
        uint8_t mqtt_en = 0;
        getU8(handle, "mqtt_en", mqtt_en);
        config.mqtt.enabled = (mqtt_en != 0);
        
        // === PWM ===
        uint8_t pwm_mode = 0;
        getU8(handle, "pwm_mode", pwm_mode);
        config.pwm.mode = static_cast<LoadMode>(pwm_mode);
        getU8(handle, "pwm_duty", config.pwm.manual_duty);
        getU8(handle, "pwm_max", config.pwm.max_duty);
        getFloat(handle, "pwm_rated", config.pwm.rated_load_w);
        getFloat(handle, "ch0_rated", config.pwm.channels[0].rated_load_w);
        getFloat(handle, "ch1_rated", config.pwm.channels[1].rated_load_w);
        getFloat(handle, "ch2_rated", config.pwm.channels[2].rated_load_w);
        getFloat(handle, "ch3_rated", config.pwm.channels[3].rated_load_w);
        getFloat(handle, "pwm_maxgrid", config.pwm.max_grid_power_w);
        
        // === Thresholds ===
        getFloat(handle, "excess_thr", config.excess_power_threshold_w);
        getFloat(handle, "hysteresis", config.hysteresis_w);
        getFloat(handle, "min_soc", config.min_battery_soc);
        
        // === Battery Priority ===
        uint8_t batt_prio = 1;  // default ON for safety
        getU8(handle, "batt_prio", batt_prio);
        config.battery_priority_mode = (batt_prio != 0);
        getFloat(handle, "batt_dis_thr", config.battery_discharge_threshold_w);
        
        // === Temperature Settings ===
        uint8_t min_temp_en = 0;
        getU8(handle, "min_temp_en", min_temp_en);
        config.min_temp_enabled = (min_temp_en != 0);
        getFloat(handle, "min_temp_w", config.min_temp_water);
        getFloat(handle, "min_temp_hys", config.min_temp_hysteresis);
        getU8(handle, "min_temp_pwm", config.min_temp_pwm);
        uint8_t min_temp_ovr = 1;  // default ON
        getU8(handle, "min_temp_ovr", min_temp_ovr);
        config.min_temp_override_all = (min_temp_ovr != 0);
        
        // === Temp Band AUTO ===
        uint8_t atb_en = 0;
        getU8(handle, "atb_en", atb_en);
        config.auto_temp_band_enabled = (atb_en != 0);
        getFloat(handle, "atb_min", config.auto_temp_min);
        getFloat(handle, "atb_max", config.auto_temp_max);
        
        // === Temp Band MANUAL ===
        uint8_t mtb_en = 0;
        getU8(handle, "mtb_en", mtb_en);
        config.manual_temp_band_enabled = (mtb_en != 0);
        getFloat(handle, "mtb_min", config.manual_temp_min);
        getFloat(handle, "mtb_max", config.manual_temp_max);
        
        // === Source ===
        getStr(handle, "src_type", config.source.type, sizeof(config.source.type));
        getStr(handle, "src_ip", config.source.ip, sizeof(config.source.ip));
        getU16(handle, "src_port", config.source.port);
        uint8_t mbid = 1;
        getU8(handle, "src_mbid", mbid);
        config.source.modbus_id = mbid;
        getStr(handle, "src_profile", config.source.profile_id, sizeof(config.source.profile_id));
        
        // === Device Name ===
        getStr(handle, "dev_name", config.device_name, sizeof(config.device_name));
        
        // === Auth ===
        uint8_t auth_en = 0;
        getU8(handle, "auth_en", auth_en);
        config.auth.enabled = (auth_en != 0);
        getStr(handle, "auth_user", config.auth.username, sizeof(config.auth.username));
        getStr(handle, "auth_pass", config.auth.password, sizeof(config.auth.password));

        // === Sensors (survive SPIFFS reflash) ===
        getStr(handle, "s_water", config.sensors.water_id, sizeof(config.sensors.water_id));
        getStr(handle, "s_triac", config.sensors.triac_id, sizeof(config.sensors.triac_id));
        getStr(handle, "s_env", config.sensors.env_id, sizeof(config.sensors.env_id));
        getStr(handle, "s_env_name", config.sensors.env_name, sizeof(config.sensors.env_name));
        getStr(handle, "s_extra1", config.sensors.extra_id, sizeof(config.sensors.extra_id));
        getStr(handle, "s_extra1_n", config.sensors.extra_name, sizeof(config.sensors.extra_name));
        getStr(handle, "s_extra2", config.sensors.extra2_id, sizeof(config.sensors.extra2_id));
        getStr(handle, "s_extra2_n", config.sensors.extra2_name, sizeof(config.sensors.extra2_name));
        getStr(handle, "s_extra3", config.sensors.extra3_id, sizeof(config.sensors.extra3_id));
        getStr(handle, "s_extra3_n", config.sensors.extra3_name, sizeof(config.sensors.extra3_name));
        getStr(handle, "s_extra4", config.sensors.extra4_id, sizeof(config.sensors.extra4_id));
        getStr(handle, "s_extra4_n", config.sensors.extra4_name, sizeof(config.sensors.extra4_name));
        getStr(handle, "s_extra5", config.sensors.extra5_id, sizeof(config.sensors.extra5_id));
        getStr(handle, "s_extra5_n", config.sensors.extra5_name, sizeof(config.sensors.extra5_name));
        getFloat(handle, "triac_max", config.sensors.triac_max_temp);

        nvs_close(handle);
        Serial.println("[NVS] Critical config loaded successfully");
        return true;
    }

    /**
     * Apaga todas as configs NVS (factory reset)
     */
    static bool erase() {
        if (!initialized_) return false;
        
        nvs_handle_t handle;
        esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
        if (err != ESP_OK) return false;
        
        err = nvs_erase_all(handle);
        nvs_commit(handle);
        nvs_close(handle);
        
        Serial.println("[NVS] All config erased");
        return (err == ESP_OK);
    }

    /**
     * Verifica se NVS tem configuração válida
     */
    static bool hasValidConfig() {
        if (!initialized_) return false;
        
        nvs_handle_t handle;
        esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
        if (err != ESP_OK) return false;
        
        uint8_t schema = 0;
        getU8(handle, "schema_ver", schema);
        nvs_close(handle);
        
        return (schema > 0);
    }

private:
    static bool initialized_;

    // Helper para guardar string
    static bool setStr(nvs_handle_t handle, const char* key, const char* value) {
        esp_err_t err = nvs_set_str(handle, key, value);
        if (err != ESP_OK) {
            Serial.printf("[NVS] setStr(%s) failed: %s\n", key, esp_err_to_name(err));
            return false;
        }
        return true;
    }

    // Helper para ler string
    static bool getStr(nvs_handle_t handle, const char* key, char* out, size_t maxLen) {
        size_t len = maxLen;
        esp_err_t err = nvs_get_str(handle, key, out, &len);
        if (err == ESP_ERR_NVS_NOT_FOUND) {
            return true;  // Not an error, just not set yet
        }
        if (err != ESP_OK) {
            Serial.printf("[NVS] getStr(%s) failed: %s\n", key, esp_err_to_name(err));
            return false;
        }
        return true;
    }

    // Helper para guardar uint8
    static bool setU8(nvs_handle_t handle, const char* key, uint8_t value) {
        esp_err_t err = nvs_set_u8(handle, key, value);
        return (err == ESP_OK);
    }

    // Helper para ler uint8
    static bool getU8(nvs_handle_t handle, const char* key, uint8_t& value) {
        esp_err_t err = nvs_get_u8(handle, key, &value);
        return (err == ESP_OK || err == ESP_ERR_NVS_NOT_FOUND);
    }

    // Helper para guardar uint16
    static bool setU16(nvs_handle_t handle, const char* key, uint16_t value) {
        esp_err_t err = nvs_set_u16(handle, key, value);
        return (err == ESP_OK);
    }

    // Helper para ler uint16
    static bool getU16(nvs_handle_t handle, const char* key, uint16_t& value) {
        esp_err_t err = nvs_get_u16(handle, key, &value);
        return (err == ESP_OK || err == ESP_ERR_NVS_NOT_FOUND);
    }

    // Helper para guardar float (como blob de 4 bytes)
    static bool setFloat(nvs_handle_t handle, const char* key, float value) {
        esp_err_t err = nvs_set_blob(handle, key, &value, sizeof(float));
        return (err == ESP_OK);
    }

    // Helper para ler float
    static bool getFloat(nvs_handle_t handle, const char* key, float& value) {
        size_t len = sizeof(float);
        esp_err_t err = nvs_get_blob(handle, key, &value, &len);
        return (err == ESP_OK || err == ESP_ERR_NVS_NOT_FOUND);
    }
};

// Static member declaration - definition in config_defs.cpp

#endif // NVS_CONFIG_H
