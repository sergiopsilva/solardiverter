#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include <ArduinoJson.h>
#include <SPIFFS.h>
#include "config.h"
#include "nvs_config.h"

// Rate limiting: minimum interval between saves (ms)
#define CONFIG_SAVE_MIN_INTERVAL_MS 2000

class ConfigManager {
public:
    // Track last save time for rate limiting
    static uint32_t last_save_ms_;
    static bool nvs_initialized_;

    /**
     * Initialize NVS subsystem. Call once at startup.
     */
    static bool initNVS() {
        if (!nvs_initialized_) {
            nvs_initialized_ = NVSConfig::init();
        }
        return nvs_initialized_;
    }

    static void resetToDefaults(SystemConfig& config) {
        SystemConfig defaultConfig; // Cria nova com defaults do construtor/inicialização
        config = defaultConfig;
    }

    /**
     * Load configuration - tries NVS first (critical), then SPIFFS (full config)
     * This provides redundancy: NVS for atomic critical settings,
     * SPIFFS for extended settings (schedules, sensors, etc.)
     */
    static bool load(SystemConfig& config) {
        bool nvs_loaded = false;
        bool spiffs_loaded = false;

        // 1. Try loading critical config from NVS first (most reliable)
        if (nvs_initialized_ && NVSConfig::hasValidConfig()) {
            nvs_loaded = NVSConfig::loadCritical(config);
            if (nvs_loaded) {
                Serial.println("[CONFIG] Critical settings loaded from NVS");
            }
        }

        // 2. Load extended config from SPIFFS (schedules, sensors, etc.)
        if (!SPIFFS.exists("/config.json")) {
            if (!nvs_loaded) {
                // No config anywhere - save defaults
                return save(config);
            }
            // NVS loaded but no SPIFFS - that's OK, save SPIFFS copy
            saveToSPIFFS(config);
            return true;
        }

        File file = SPIFFS.open("/config.json", "r");
        if (!file) {
            return nvs_loaded; // Return NVS result if SPIFFS failed
        }

        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, file);
        file.close();

        if (error) {
            Serial.printf("[CONFIG] SPIFFS JSON parse error: %s\n", error.c_str());
            if (nvs_loaded) {
                Serial.println("[CONFIG] Using NVS config (SPIFFS corrupted)");
                // Re-save SPIFFS from NVS data
                saveToSPIFFS(config);
                return true;
            }
            return false;
        }
        
        spiffs_loaded = true;

        // Basic setings
        strlcpy(config.device_name, doc["device_name"] | "SolarDiverter", sizeof(config.device_name));
        
        // Time
        strlcpy(config.ntp_server, doc["ntp_server"] | "pool.ntp.org", sizeof(config.ntp_server));
        strlcpy(config.timezone, doc["timezone"] | "WET0WEST,M3.5.0/1,M10.5.0", sizeof(config.timezone));
        strlcpy(config.language, doc["language"] | "pt", sizeof(config.language));
        
        // WiFi
        strlcpy(config.wifi.ssid, doc["wifi_ssid"] | "", sizeof(config.wifi.ssid));
        strlcpy(config.wifi.password, doc["wifi_pass"] | "", sizeof(config.wifi.password));
        strlcpy(config.wifi.ssid_backup, doc["wifi_ssid_backup"] | "", sizeof(config.wifi.ssid_backup));
        strlcpy(config.wifi.password_backup, doc["wifi_pass_backup"] | "", sizeof(config.wifi.password_backup));
        config.wifi.dhcp = doc["wifi_dhcp"] | true;
        strlcpy(config.wifi.static_ip, doc["wifi_static_ip"] | "192.168.1.1", sizeof(config.wifi.static_ip));
        strlcpy(config.wifi.gateway, doc["wifi_gateway"] | "192.168.1.1", sizeof(config.wifi.gateway));
        strlcpy(config.wifi.subnet, doc["wifi_subnet"] | "255.255.255.0", sizeof(config.wifi.subnet));
        strlcpy(config.wifi.dns1, doc["wifi_dns1"] | "192.168.1.1", sizeof(config.wifi.dns1));
        strlcpy(config.wifi.dns2, doc["wifi_dns2"] | "8.8.8.8", sizeof(config.wifi.dns2));

        // Shelly EM
        strlcpy(config.shelly_em.ip, doc["shelly_em_ip"] | "0.0.0.0", sizeof(config.shelly_em.ip));
        config.shelly_em.enabled = doc["shelly_em_enabled"] | false;

        // Shelly 3EM
        strlcpy(config.shelly_3em.ip, doc["shelly_3em_ip"] | "0.0.0.0", sizeof(config.shelly_3em.ip));
        config.shelly_3em.enabled = doc["shelly_3em_enabled"] | false;
        // Shelly 3EM Phase Configuration
        config.shelly_3em.phase_mode = static_cast<PhaseCalcMode>(doc["shelly_3em_phase_mode"] | 0);
        config.shelly_3em.diverter_phase = doc["shelly_3em_diverter_phase"] | 1;
        config.shelly_3em.diverter_phase_max_w = doc["shelly_3em_diverter_phase_max_w"] | 3680.0f;
        config.shelly_3em.phase_protection_enabled = doc["shelly_3em_phase_protection"] | false;

        // PWM & Load Mode
        config.pwm.mode = static_cast<LoadMode>(doc["pwm_mode"] | static_cast<int>(LoadMode::OFF));
        config.pwm.manual_duty = doc["pwm_manual_duty"] | 0;
        config.pwm.max_duty = doc["pwm_max_duty"] | 255;
        config.pwm.rated_load_w = doc["pwm_rated_load_w"] | 2000.0f;
        config.pwm.max_grid_power_w = doc["max_import_power_w"] | 4000.0f;
        config.pwm.frequency = doc["pwm_frequency"] | 10.0f;

        // Sensors
        if (doc["sensors"].is<JsonObject>()) {
            JsonObject sensors = doc["sensors"];
            strlcpy(config.sensors.water_id, sensors["water_id"] | "", sizeof(config.sensors.water_id));
            strlcpy(config.sensors.triac_id, sensors["triac_id"] | "", sizeof(config.sensors.triac_id));
            strlcpy(config.sensors.env_id, sensors["env_id"] | "", sizeof(config.sensors.env_id));
            strlcpy(config.sensors.extra_id, sensors["extra_id"] | "", sizeof(config.sensors.extra_id));
            strlcpy(config.sensors.extra_name, sensors["extra_name"] | "", sizeof(config.sensors.extra_name));
            uint8_t saved_pin = sensors["one_wire_pin"] | 2;
            if (saved_pin != 2 && saved_pin != 18 && saved_pin != 19 && saved_pin != 23) {
                saved_pin = 2;
            }
            config.sensors.one_wire_pin = saved_pin;
            config.sensors.triac_max_temp = sensors["triac_max_temp"] | 65.0f;
        }

        // Inversor (legado)
        config.inversor.enabled = doc["inversor_enabled"] | false;
        config.inversor.slave_id = doc["inversor_slave_id"] | 1;

        // Modular Source
        if (doc["source"].is<JsonObject>()) {
            JsonObject s = doc["source"];
            strlcpy(config.source.type, s["type"] | "simulated", sizeof(config.source.type));
            strlcpy(config.source.profile_id, s["profile_id"] | "", sizeof(config.source.profile_id));
            strlcpy(config.source.ip, s["ip"] | "192.168.1.55", sizeof(config.source.ip));
            strlcpy(config.source.username, s["username"] | "admin", sizeof(config.source.username));
            if (!s["password"].isNull()) {
                strlcpy(config.source.password, s["password"], sizeof(config.source.password));
            }
            config.source.port = s["port"] | 502;
            config.source.modbus_id = s["modbus_id"] | 1;
            config.source.grid_reg = s["grid_reg"] | 0;
            config.source.pv_reg = s["pv_reg"] | 0;
            config.source.soc_reg = s["soc_reg"] | 0;
            config.source.batt_power_reg = s["batt_power_reg"] | 0;
            config.source.scale_factor = s["scale_factor"] | 1.0f;
            config.source.is_rtu_over_tcp = s["is_rtu_over_tcp"] | false;
            config.source.rx_pin = s["rx_pin"] | 16;
            config.source.tx_pin = s["tx_pin"] | 17;
            config.source.de_pin = s["de_pin"] | -1;

            // MQTT-based source overrides
            strlcpy(config.source.mqtt_broker, s["mqtt_broker"] | "", sizeof(config.source.mqtt_broker));
            config.source.mqtt_port = s["mqtt_port"] | 1883;
            strlcpy(config.source.mqtt_user, s["mqtt_user"] | "", sizeof(config.source.mqtt_user));
            if (!s["mqtt_pass"].isNull()) {
                strlcpy(config.source.mqtt_pass, s["mqtt_pass"], sizeof(config.source.mqtt_pass));
            }
            strlcpy(config.source.mqtt_topic_grid, s["mqtt_topic_grid"] | "", sizeof(config.source.mqtt_topic_grid));
            strlcpy(config.source.mqtt_topic_solar, s["mqtt_topic_solar"] | "", sizeof(config.source.mqtt_topic_solar));
            strlcpy(config.source.mqtt_topic_battery, s["mqtt_topic_battery"] | "", sizeof(config.source.mqtt_topic_battery));
            strlcpy(config.source.mqtt_topic_soc, s["mqtt_topic_soc"] | "", sizeof(config.source.mqtt_topic_soc));
            config.source.invert_battery_sign = s["invert_battery_sign"] | false;
            config.source.use_input_registers = s["use_input_registers"] | false;
            config.source.use_32bit_registers = s["use_32bit_registers"] | true;
            config.source.swap_words = s["swap_words"] | false;
        }

        // Auth
        config.auth.enabled = doc["auth_enabled"] | false;
        strlcpy(config.auth.username, doc["auth_username"] | "admin", sizeof(config.auth.username));
        if (!doc["auth_password"].isNull()) {
            strlcpy(config.auth.password, doc["auth_password"], sizeof(config.auth.password));
        }

        // Thresholds
        config.excess_power_threshold_w = doc["excess_power_threshold_w"] | 100.0f;
        config.hysteresis_w = doc["hysteresis_w"] | 50.0f;
        config.min_battery_soc = doc["min_battery_soc"] | 0.0f;
        
        // Battery Priority Mode
        config.battery_priority_mode = doc["battery_priority_mode"] | false;
        config.battery_discharge_threshold_w = doc["battery_discharge_threshold_w"] | 50.0f;

        // Load Meter
        config.load_meter_enabled = doc["load_meter_enabled"] | false;
        strlcpy(config.load_meter_ip,       doc["load_meter_ip"]       | "", sizeof(config.load_meter_ip));
        strlcpy(config.load_meter_username, doc["load_meter_username"] | "", sizeof(config.load_meter_username));
        strlcpy(config.load_meter_password, doc["load_meter_password"] | "", sizeof(config.load_meter_password));

        // Min Temperature Safety
        config.min_temp_enabled = doc["min_temp_enabled"] | false;
        config.min_temp_water = doc["min_temp_water"] | 45.0f;
        config.min_temp_hysteresis = doc["min_temp_hysteresis"] | 3.0f;
        config.min_temp_pwm = doc["min_temp_pwm"] | 255;
        
        // Temperature Band Control
        config.auto_temp_band_enabled = doc["auto_temp_band_enabled"] | false;
        config.auto_temp_min = doc["auto_temp_min"] | 40.0f;
        config.auto_temp_max = doc["auto_temp_max"] | 65.0f;
        config.manual_temp_band_enabled = doc["manual_temp_band_enabled"] | false;
        config.manual_temp_min = doc["manual_temp_min"] | 40.0f;
        config.manual_temp_max = doc["manual_temp_max"] | 65.0f;
        
        // MQTT main config (top-level)
        strlcpy(config.mqtt.broker, doc["mqtt_broker"] | "", sizeof(config.mqtt.broker));
        config.mqtt.port = doc["mqtt_port"] | 1883;
        strlcpy(config.mqtt.username, doc["mqtt_username"] | "", sizeof(config.mqtt.username));
        if (!doc["mqtt_password"].isNull()) {
            strlcpy(config.mqtt.password, doc["mqtt_password"], sizeof(config.mqtt.password));
        }
        config.mqtt.enabled = doc["mqtt_enabled"] | false;
        
        // System / Time
        config.display_timeout_s = doc["display_timeout_s"] | 180;
        strlcpy(config.ntp_server, doc["ntp_server"] | "pool.ntp.org", sizeof(config.ntp_server));
        strlcpy(config.timezone, doc["timezone"] | "WET0WEST,M3.5.0/1,M10.5.0", sizeof(config.timezone));
        
        // Load Schedules
        if (doc["schedules"].is<JsonArray>()) {
            JsonArray sched = doc["schedules"];
            for (int i = 0; i < 4 && i < sched.size(); i++) {
                config.schedules[i].enabled = sched[i]["enabled"] | false;
                config.schedules[i].start_hour = sched[i]["start_hour"] | 0;
                config.schedules[i].start_min = sched[i]["start_min"] | 0;
                config.schedules[i].end_hour = sched[i]["end_hour"] | 0;
                config.schedules[i].end_min = sched[i]["end_min"] | 0;
                
                // Defaults if missing
                config.schedules[i].pwm_duty = sched[i]["pwm_duty"] | 178; // 70%
                config.schedules[i].temp_min = sched[i]["temp_min"] | 45.0f;
                config.schedules[i].temp_max = sched[i]["temp_max"] | 60.0f;
                config.schedules[i].days = sched[i]["days"] | 0x7F;
                config.schedules[i].use_temp_sensor = sched[i]["use_temp_sensor"] | true;
                config.schedules[i].channel_id = sched[i]["channel_id"] | 0;
            }
        }

        // If NVS was loaded, the critical configs are already set.
        // Only load from SPIFFS values that NVS doesn't override.
        // For safety, if NVS was loaded, we keep those values for critical fields.
        if (!nvs_loaded) {
            // Load critical fields from SPIFFS only if NVS wasn't available
            strlcpy(config.wifi.ssid, doc["wifi_ssid"] | "", sizeof(config.wifi.ssid));
            strlcpy(config.wifi.password, doc["wifi_pass"] | "", sizeof(config.wifi.password));
            strlcpy(config.mqtt.broker, doc["mqtt_broker"] | "", sizeof(config.mqtt.broker));
            config.mqtt.port = doc["mqtt_port"] | 1883;
            config.mqtt.enabled = doc["mqtt_enabled"] | false;
            config.pwm.mode = static_cast<LoadMode>(doc["pwm_mode"] | 0);
            config.pwm.manual_duty = doc["pwm_manual_duty"] | 0;
            config.excess_power_threshold_w = doc["excess_power_threshold_w"] | 100.0f;
            // ... other critical fields already in load() above
        }

        return true;
    }

    /**
     * Save configuration - writes to both NVS (atomic, critical) and SPIFFS (full)
     * Rate-limited to prevent rapid successive writes that can corrupt SPIFFS.
     */
    static bool save(const SystemConfig& config) {
        // Rate limiting - ignore saves that come too fast
        uint32_t now = millis();
        if (last_save_ms_ > 0 && (now - last_save_ms_) < CONFIG_SAVE_MIN_INTERVAL_MS) {
            Serial.printf("[CONFIG] Save rate-limited (wait %dms)\n", 
                         CONFIG_SAVE_MIN_INTERVAL_MS - (now - last_save_ms_));
            // Still return true - config is in memory, will be saved next time
            return true;
        }
        last_save_ms_ = now;

        Serial.println("[CONFIG] Saving configuration...");
        bool nvs_ok = false;
        bool spiffs_ok = false;

        // 1. Save critical config to NVS first (atomic, power-safe)
        if (nvs_initialized_) {
            nvs_ok = NVSConfig::saveCritical(config);
            if (nvs_ok) {
                Serial.println("[CONFIG] Critical settings saved to NVS (atomic)");
            } else {
                Serial.println("[CONFIG] WARNING: NVS save failed!");
            }
        }

        // 2. Save full config to SPIFFS (for extended settings)
        spiffs_ok = saveToSPIFFS(config);

        // Success if at least NVS worked (critical settings safe)
        return nvs_ok || spiffs_ok;
    }

    /**
     * Internal: Save to SPIFFS only (for extended config)
     */
    static bool saveToSPIFFS(const SystemConfig& config) {
        Serial.println("[CONFIG] Saving to SPIFFS...");
        File file = SPIFFS.open("/config.json", "w");
        if (!file) {
            Serial.println("[ERROR] Failed to open /config.json for writing");
            return false;
        }

        JsonDocument doc;
        doc["device_name"] = config.device_name;
        
        // Time
        doc["ntp_server"] = config.ntp_server;
        doc["timezone"] = config.timezone;
        doc["language"] = config.language;
        
        // Schedules
        JsonArray sched = doc["schedules"].to<JsonArray>();
        for (int i = 0; i < 4; i++) {
            JsonObject s = sched.add<JsonObject>();
            s["enabled"] = config.schedules[i].enabled;
            s["start_hour"] = config.schedules[i].start_hour;
            s["start_min"] = config.schedules[i].start_min;
            s["end_hour"] = config.schedules[i].end_hour;
            s["end_min"] = config.schedules[i].end_min;
            s["pwm_duty"] = config.schedules[i].pwm_duty;
            s["temp_min"] = config.schedules[i].temp_min;
            s["temp_max"] = config.schedules[i].temp_max;
            s["days"] = config.schedules[i].days;
            s["use_temp_sensor"] = config.schedules[i].use_temp_sensor;
            s["channel_id"] = config.schedules[i].channel_id;
        }

        doc["wifi_ssid"] = config.wifi.ssid;
        doc["wifi_pass"] = config.wifi.password;
        doc["wifi_ssid_backup"] = config.wifi.ssid_backup;
        doc["wifi_pass_backup"] = config.wifi.password_backup;
        doc["wifi_dhcp"] = config.wifi.dhcp;
        doc["wifi_static_ip"] = config.wifi.static_ip;
        doc["wifi_gateway"] = config.wifi.gateway;
        doc["wifi_subnet"] = config.wifi.subnet;
        doc["wifi_dns1"] = config.wifi.dns1;
        doc["wifi_dns2"] = config.wifi.dns2;
        doc["shelly_em_ip"] = config.shelly_em.ip;
        doc["shelly_em_enabled"] = config.shelly_em.enabled;
        doc["shelly_3em_ip"] = config.shelly_3em.ip;
        doc["shelly_3em_enabled"] = config.shelly_3em.enabled;
        doc["shelly_3em_phase_mode"] = static_cast<int>(config.shelly_3em.phase_mode);
        doc["shelly_3em_diverter_phase"] = config.shelly_3em.diverter_phase;
        doc["shelly_3em_diverter_phase_max_w"] = config.shelly_3em.diverter_phase_max_w;
        doc["shelly_3em_phase_protection"] = config.shelly_3em.phase_protection_enabled;
        doc["pwm_mode"] = static_cast<int>(config.pwm.mode);
        doc["pwm_manual_duty"] = config.pwm.manual_duty;
        doc["pwm_max_duty"] = config.pwm.max_duty;
        doc["pwm_rated_load_w"] = config.pwm.rated_load_w;
        doc["max_import_power_w"] = config.pwm.max_grid_power_w;
        doc["pwm_frequency"] = config.pwm.frequency;

        doc["display_timeout_s"] = config.display_timeout_s;
        
        // Sensors
        JsonObject sensors = doc["sensors"].to<JsonObject>();
        sensors["water_id"] = config.sensors.water_id;
        sensors["triac_id"] = config.sensors.triac_id;
        sensors["env_id"] = config.sensors.env_id;
        sensors["extra_id"] = config.sensors.extra_id;
        sensors["extra_name"] = config.sensors.extra_name;
        sensors["one_wire_pin"] = config.sensors.one_wire_pin;
        sensors["triac_max_temp"] = config.sensors.triac_max_temp;

        doc["inversor_enabled"] = config.inversor.enabled;
        doc["inversor_slave_id"] = config.inversor.slave_id;
        
        // Modular Source
        JsonObject source = doc["source"].to<JsonObject>();
        source["type"] = config.source.type;
        source["profile_id"] = config.source.profile_id;
        source["ip"] = config.source.ip;
        source["port"] = config.source.port;
        source["modbus_id"] = config.source.modbus_id;
        source["grid_reg"] = config.source.grid_reg;
        source["pv_reg"] = config.source.pv_reg;
        source["soc_reg"] = config.source.soc_reg;
        source["batt_power_reg"] = config.source.batt_power_reg;
        source["scale_factor"] = config.source.scale_factor;
        source["is_rtu_over_tcp"] = config.source.is_rtu_over_tcp;
        source["rx_pin"] = config.source.rx_pin;
        source["tx_pin"] = config.source.tx_pin;
        source["de_pin"] = config.source.de_pin;
        source["username"] = config.source.username;
        source["password"] = config.source.password;
        source["mqtt_broker"] = config.source.mqtt_broker;
        source["mqtt_port"] = config.source.mqtt_port;
        source["mqtt_user"] = config.source.mqtt_user;
        source["mqtt_pass"] = config.source.mqtt_pass;
        source["mqtt_topic_grid"] = config.source.mqtt_topic_grid;
        source["mqtt_topic_solar"] = config.source.mqtt_topic_solar;
        source["mqtt_topic_battery"] = config.source.mqtt_topic_battery;
        source["mqtt_topic_soc"] = config.source.mqtt_topic_soc;
        source["invert_battery_sign"] = config.source.invert_battery_sign;
        source["use_input_registers"] = config.source.use_input_registers;
        source["use_32bit_registers"] = config.source.use_32bit_registers;
        source["swap_words"] = config.source.swap_words;

        // MQTT main config (top-level)
        doc["mqtt_broker"] = config.mqtt.broker;
        doc["mqtt_port"] = config.mqtt.port;
        doc["mqtt_username"] = config.mqtt.username;
        doc["mqtt_password"] = config.mqtt.password;
        doc["mqtt_enabled"] = config.mqtt.enabled;

        // Auth
        doc["auth_enabled"] = config.auth.enabled;
        doc["auth_username"] = config.auth.username;
        doc["auth_password"] = config.auth.password;

        doc["excess_power_threshold_w"] = config.excess_power_threshold_w;
        doc["hysteresis_w"] = config.hysteresis_w;
        doc["min_battery_soc"] = config.min_battery_soc;
        
        // Battery Priority Mode
        doc["battery_priority_mode"] = config.battery_priority_mode;
        doc["battery_discharge_threshold_w"] = config.battery_discharge_threshold_w;

        // Load Meter
        doc["load_meter_enabled"]  = config.load_meter_enabled;
        doc["load_meter_ip"]       = config.load_meter_ip;
        doc["load_meter_username"] = config.load_meter_username;
        doc["load_meter_password"] = config.load_meter_password;

        // Min Temperature Safety
        doc["min_temp_enabled"] = config.min_temp_enabled;
        doc["min_temp_water"] = config.min_temp_water;
        doc["min_temp_hysteresis"] = config.min_temp_hysteresis;
        doc["min_temp_pwm"] = config.min_temp_pwm;

        // Temperature Band Control
        doc["auto_temp_band_enabled"] = config.auto_temp_band_enabled;
        doc["auto_temp_min"] = config.auto_temp_min;
        doc["auto_temp_max"] = config.auto_temp_max;
        doc["manual_temp_band_enabled"] = config.manual_temp_band_enabled;
        doc["manual_temp_min"] = config.manual_temp_min;
        doc["manual_temp_max"] = config.manual_temp_max;

        if (serializeJson(doc, file) == 0) {
            Serial.println("[ERROR] Falha ao serializar config para /config.json");
            file.close();
            return false;
        }

        file.flush();  // Ensure data is written to flash before close
        file.close();
        Serial.println("[CONFIG] SPIFFS config saved successfully");
        return true;
    }

    /**
     * Force immediate save (bypass rate limiting)
     * Use only when absolutely necessary (e.g., before reboot)
     */
    static bool saveImmediate(const SystemConfig& config) {
        last_save_ms_ = 0;  // Reset rate limiter
        return save(config);
    }

    /**
     * Factory reset - erase both NVS and SPIFFS config
     */
    static bool factoryReset() {
        Serial.println("[CONFIG] Factory reset...");
        bool ok = true;
        
        // Erase NVS
        if (nvs_initialized_) {
            ok &= NVSConfig::erase();
        }
        
        // Erase SPIFFS config
        if (SPIFFS.exists("/config.json")) {
            ok &= SPIFFS.remove("/config.json");
        }
        
        Serial.println(ok ? "[CONFIG] Factory reset complete" : "[CONFIG] Factory reset had errors");
        return ok;
    }
};

// Static member declarations - definitions in config_defs.cpp

#endif // CONFIG_MANAGER_H
