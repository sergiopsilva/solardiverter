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

    // Helper: load EnergySourceConfig from a JsonObject
    static void loadSourceFromJson(JsonObject s, EnergySourceConfig& src) {
        strlcpy(src.type, s["type"] | "simulated", sizeof(src.type));
        strlcpy(src.profile_id, s["profile_id"] | "", sizeof(src.profile_id));
        strlcpy(src.ip, s["ip"] | "192.168.1.55", sizeof(src.ip));
        strlcpy(src.username, s["username"] | "admin", sizeof(src.username));
        if (!s["password"].isNull()) strlcpy(src.password, s["password"], sizeof(src.password));
        src.port = s["port"] | 502;
        src.modbus_id = s["modbus_id"] | 1;
        src.grid_reg = s["grid_reg"] | 0;
        src.pv_reg = s["pv_reg"] | 0;
        src.soc_reg = s["soc_reg"] | 0;
        src.batt_power_reg = s["batt_power_reg"] | 0;
        src.scale_factor = s["scale_factor"] | 1.0f;
        src.phase_count = s["phase_count"] | (uint8_t)1;
        src.grid_reg_l2 = s["grid_reg_l2"] | 0;
        src.grid_reg_l3 = s["grid_reg_l3"] | 0;
        src.load_reg = s["load_reg"] | 0;
        src.load_reg_l2 = s["load_reg_l2"] | 0;
        src.load_reg_l3 = s["load_reg_l3"] | 0;
        src.is_rtu_over_tcp = s["is_rtu_over_tcp"] | false;
        src.rx_pin = s["rx_pin"] | 16;
        src.tx_pin = s["tx_pin"] | 17;
        src.de_pin = s["de_pin"] | -1;
        strlcpy(src.mqtt_broker, s["mqtt_broker"] | "", sizeof(src.mqtt_broker));
        src.mqtt_port = s["mqtt_port"] | 1883;
        strlcpy(src.mqtt_user, s["mqtt_user"] | "", sizeof(src.mqtt_user));
        if (!s["mqtt_pass"].isNull()) strlcpy(src.mqtt_pass, s["mqtt_pass"], sizeof(src.mqtt_pass));
        strlcpy(src.mqtt_topic_grid, s["mqtt_topic_grid"] | "", sizeof(src.mqtt_topic_grid));
        strlcpy(src.mqtt_topic_solar, s["mqtt_topic_solar"] | "", sizeof(src.mqtt_topic_solar));
        strlcpy(src.mqtt_topic_battery, s["mqtt_topic_battery"] | "", sizeof(src.mqtt_topic_battery));
        strlcpy(src.mqtt_topic_soc, s["mqtt_topic_soc"] | "", sizeof(src.mqtt_topic_soc));
        src.invert_battery_sign = s["invert_battery_sign"] | false;
        src.use_input_registers = s["use_input_registers"] | false;
        src.use_32bit_registers = s["use_32bit_registers"] | true;
        src.swap_words = s["swap_words"] | false;
        src.soc_scale_10 = s["soc_scale_10"] | true;
        src.use_solarman_v5 = s["use_solarman_v5"] | false;
        src.logger_sn = s["logger_sn"] | (uint32_t)0;
        strlcpy(src.sems_plant_id, s["sems_plant_id"] | "", sizeof(src.sems_plant_id));
    }

    // Helper: serialize EnergySourceConfig into a JsonObject
    static void saveSourceToJson(JsonObject s, const EnergySourceConfig& src) {
        s["type"] = src.type;
        s["profile_id"] = src.profile_id;
        s["ip"] = src.ip;
        s["port"] = src.port;
        s["modbus_id"] = src.modbus_id;
        s["grid_reg"] = src.grid_reg;
        s["pv_reg"] = src.pv_reg;
        s["soc_reg"] = src.soc_reg;
        s["batt_power_reg"] = src.batt_power_reg;
        s["scale_factor"] = src.scale_factor;
        s["phase_count"] = src.phase_count;
        s["grid_reg_l2"] = src.grid_reg_l2;
        s["grid_reg_l3"] = src.grid_reg_l3;
        s["load_reg"] = src.load_reg;
        s["load_reg_l2"] = src.load_reg_l2;
        s["load_reg_l3"] = src.load_reg_l3;
        s["is_rtu_over_tcp"] = src.is_rtu_over_tcp;
        s["rx_pin"] = src.rx_pin;
        s["tx_pin"] = src.tx_pin;
        s["de_pin"] = src.de_pin;
        s["username"] = src.username;
        s["password"] = src.password;
        s["mqtt_broker"] = src.mqtt_broker;
        s["mqtt_port"] = src.mqtt_port;
        s["mqtt_user"] = src.mqtt_user;
        s["mqtt_pass"] = src.mqtt_pass;
        s["mqtt_topic_grid"] = src.mqtt_topic_grid;
        s["mqtt_topic_solar"] = src.mqtt_topic_solar;
        s["mqtt_topic_battery"] = src.mqtt_topic_battery;
        s["mqtt_topic_soc"] = src.mqtt_topic_soc;
        s["invert_battery_sign"] = src.invert_battery_sign;
        s["use_input_registers"] = src.use_input_registers;
        s["use_32bit_registers"] = src.use_32bit_registers;
        s["swap_words"] = src.swap_words;
        s["soc_scale_10"] = src.soc_scale_10;
        s["use_solarman_v5"] = src.use_solarman_v5;
        s["logger_sn"] = src.logger_sn;
        s["sems_plant_id"] = src.sems_plant_id;
    }

    /**
     * Initialize NVS subsystem. Call once at startup.
     */
    static bool initNVS() {
        if (!nvs_initialized_) {
            nvs_initialized_ = NVSConfig::init();
        }
        return nvs_initialized_;
    }

    /**
     * Export config to JSON string (for /config/export endpoint)
     */
    static void toJson(const SystemConfig& config, String& out) {
        // We reuse saveToSPIFFS logic but serialize to string instead of file.
        // Write to a temporary SPIFFS file and read it back to avoid duplicating
        // the large serialization block.
        saveToSPIFFS(config);
        File f = SPIFFS.open("/config.json", "r");
        if (f) {
            out = f.readString();
            f.close();
        }
    }

    /**
     * Import config from JSON string (for /config/import endpoint)
     * Validates JSON, writes to SPIFFS, then loads — returns false on parse error.
     */
    static bool fromJson(const String& json, SystemConfig& config) {
        // Validate JSON first
        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, json);
        if (err) return false;

        // Write to SPIFFS so load() can read it
        File f = SPIFFS.open("/config.json", "w");
        if (!f) return false;
        f.print(json);
        f.flush();
        f.close();

        // Load from the file we just wrote
        return load(config);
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
        strlcpy(config.ui_theme, doc["ui_theme"] | "dark", sizeof(config.ui_theme));
        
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
        
        // Shelly Pro 3EM (Gen2/Gen3 - mesmas opções que Gen1)
        strlcpy(config.shelly_pro_3em.ip, doc["shelly_pro_3em_ip"] | "0.0.0.0", sizeof(config.shelly_pro_3em.ip));
        config.shelly_pro_3em.enabled = doc["shelly_pro_3em_enabled"] | false;
        // Shelly Pro 3EM Phase Configuration (idêntica ao Gen1)
        config.shelly_pro_3em.phase_mode = static_cast<PhaseCalcMode>(doc["shelly_pro_3em_phase_mode"] | 0);
        config.shelly_pro_3em.diverter_phase = doc["shelly_pro_3em_diverter_phase"] | 1;
        config.shelly_pro_3em.diverter_phase_max_w = doc["shelly_pro_3em_diverter_phase_max_w"] | 3680.0f;
        config.shelly_pro_3em.phase_protection_enabled = doc["shelly_pro_3em_phase_protection"] | false;

        // PWM & Load Mode
        config.pwm.mode = static_cast<LoadMode>(doc["pwm_mode"] | static_cast<int>(LoadMode::OFF));
        config.pwm.manual_duty = doc["pwm_manual_duty"] | 0;
        config.pwm.max_duty = doc["pwm_max_duty"] | 255;
        config.pwm.rated_load_w = doc["pwm_rated_load_w"] | 2000.0f;
        config.pwm.max_grid_power_w = doc["max_import_power_w"] | 4000.0f;
        config.pwm.frequency = doc["pwm_frequency"] | 10.0f;

        // Cascade multi-channel (v1.2.0+)
        config.pwm.cascade_enabled = doc["pwm_cascade_enabled"] | false;
        if (doc["pwm_channels"].is<JsonArray>()) {
            JsonArray arr = doc["pwm_channels"].as<JsonArray>();
            for (size_t i = 0; i < 4 && i < arr.size(); i++) {
                JsonObject c = arr[i].as<JsonObject>();
                config.pwm.channels[i].enabled = c["enabled"] | (i == 0);
                config.pwm.channels[i].rated_load_w = c["rated_load_w"] | 2000.0f;
                config.pwm.channels[i].max_duty = c["max_duty"] | 255;
                config.pwm.channels[i].min_duty = c["min_duty"] | 0;
                config.pwm.channels[i].order = c["order"] | (uint8_t)(i + 1);
                config.pwm.channels[i].spillover_on_pct = c["spillover_on_pct"] | 90;
                config.pwm.channels[i].spillover_off_pct = c["spillover_off_pct"] | 80;
                // v1.4.0 per-channel mode and auto_start_pct
                config.pwm.channels[i].mode = static_cast<LoadMode>(c["ch_mode"] | static_cast<int>(LoadMode::AUTO));
                config.pwm.channels[i].manual_duty = c["ch_manual_duty"] | 178;
                config.pwm.channels[i].auto_start_ch  = c["auto_start_ch"]  | 0;
                if (config.pwm.channels[i].auto_start_ch > 3) config.pwm.channels[i].auto_start_ch = 0;
                config.pwm.channels[i].auto_start_pct = c["auto_start_pct"] | 0;
                if (config.pwm.channels[i].auto_start_pct > 100) config.pwm.channels[i].auto_start_pct = 100;
                config.pwm.channels[i].boost_duration_min = c["boost_duration_min"] | 0;
                config.pwm.channels[i].boost_duty = c["boost_duty"] | 255;
                const char* nm = c["name"] | "";
                if (nm && *nm) strlcpy(config.pwm.channels[i].name, nm, sizeof(config.pwm.channels[i].name));
                // Sanitize
                if (config.pwm.channels[i].order < 1 || config.pwm.channels[i].order > 4) config.pwm.channels[i].order = i + 1;
                if (config.pwm.channels[i].spillover_on_pct > 100) config.pwm.channels[i].spillover_on_pct = 100;
                if (config.pwm.channels[i].spillover_off_pct >= config.pwm.channels[i].spillover_on_pct)
                    config.pwm.channels[i].spillover_off_pct = (config.pwm.channels[i].spillover_on_pct > 10) ? (config.pwm.channels[i].spillover_on_pct - 10) : 0;
                // v1.3.0 per-channel temperature control
                const char* role = c["temp_sensor_role"] | "";
                strlcpy(config.pwm.channels[i].temp_sensor_role, role, sizeof(config.pwm.channels[i].temp_sensor_role));
                config.pwm.channels[i].temp_min_enabled = c["temp_min_enabled"] | false;
                config.pwm.channels[i].temp_min_C = c["temp_min_C"] | 40.0f;
                config.pwm.channels[i].temp_min_duty = c["temp_min_duty"] | 178;
                config.pwm.channels[i].temp_max_enabled = c["temp_max_enabled"] | false;
                config.pwm.channels[i].temp_max_C = c["temp_max_C"] | 60.0f;
                config.pwm.channels[i].temp_hysteresis_C = c["temp_hysteresis_C"] | 2.0f;
                // v1.3.0 banda AUTO/MANUAL por canal
                config.pwm.channels[i].auto_band_enabled   = c["auto_band_enabled"]   | false;
                config.pwm.channels[i].auto_band_min_C     = c["auto_band_min_C"]     | 40.0f;
                config.pwm.channels[i].auto_band_max_C     = c["auto_band_max_C"]     | 65.0f;
                config.pwm.channels[i].manual_band_enabled = c["manual_band_enabled"] | false;
                config.pwm.channels[i].manual_band_min_C   = c["manual_band_min_C"]   | 40.0f;
                config.pwm.channels[i].manual_band_max_C   = c["manual_band_max_C"]   | 65.0f;
            }
        }

        // Sensors
        if (doc["sensors"].is<JsonObject>()) {
            JsonObject sensors = doc["sensors"];
            strlcpy(config.sensors.water_id, sensors["water_id"] | "", sizeof(config.sensors.water_id));
            strlcpy(config.sensors.triac_id, sensors["triac_id"] | "", sizeof(config.sensors.triac_id));
            strlcpy(config.sensors.env_id, sensors["env_id"] | "", sizeof(config.sensors.env_id));
            strlcpy(config.sensors.extra_id, sensors["extra_id"] | "", sizeof(config.sensors.extra_id));
            strlcpy(config.sensors.extra_name, sensors["extra_name"] | "", sizeof(config.sensors.extra_name));
            strlcpy(config.sensors.extra2_id, sensors["extra2_id"] | "", sizeof(config.sensors.extra2_id));
            strlcpy(config.sensors.extra2_name, sensors["extra2_name"] | "", sizeof(config.sensors.extra2_name));
            strlcpy(config.sensors.extra3_id, sensors["extra3_id"] | "", sizeof(config.sensors.extra3_id));
            strlcpy(config.sensors.extra3_name, sensors["extra3_name"] | "", sizeof(config.sensors.extra3_name));
            strlcpy(config.sensors.extra4_id, sensors["extra4_id"] | "", sizeof(config.sensors.extra4_id));
            strlcpy(config.sensors.extra4_name, sensors["extra4_name"] | "", sizeof(config.sensors.extra4_name));
            strlcpy(config.sensors.extra5_id, sensors["extra5_id"] | "", sizeof(config.sensors.extra5_id));
            strlcpy(config.sensors.extra5_name, sensors["extra5_name"] | "", sizeof(config.sensors.extra5_name));
            strlcpy(config.sensors.env_name, sensors["env_name"] | "", sizeof(config.sensors.env_name));
            uint8_t saved_pin = sensors["one_wire_pin"] | 2;
            if (saved_pin != 2 && saved_pin != 18 && saved_pin != 19 && saved_pin != 23) saved_pin = 2;
            config.sensors.one_wire_pin = saved_pin;
            config.sensors.triac_max_temp = sensors["triac_max_temp"] | 65.0f;
        }

        // Inversor (legado)
        config.inversor.enabled = doc["inversor_enabled"] | false;
        config.inversor.slave_id = doc["inversor_slave_id"] | 1;

        // Modular Source (PRIMARY)
        if (doc["source"].is<JsonObject>()) {
            loadSourceFromJson(doc["source"].as<JsonObject>(), config.source);
        }

        // Secondary PV sources (PRO)
        config.source_pv1_enabled = doc["source_pv1_enabled"] | false;
        config.source_pv2_enabled = doc["source_pv2_enabled"] | false;
        if (doc["source_pv1"].is<JsonObject>()) {
            loadSourceFromJson(doc["source_pv1"].as<JsonObject>(), config.source_pv1);
        }
        if (doc["source_pv2"].is<JsonObject>()) {
            loadSourceFromJson(doc["source_pv2"].as<JsonObject>(), config.source_pv2);
        }

        // AC-coupled battery source (PRO)
        config.source_battery_enabled = doc["source_battery_enabled"] | false;
        if (doc["source_battery"].is<JsonObject>()) {
            loadSourceFromJson(doc["source_battery"].as<JsonObject>(), config.source_battery);
        }

        // Load Meter (PRO)
        config.load_meter_enabled = doc["load_meter_enabled"] | false;
        strlcpy(config.load_meter_ip,       doc["load_meter_ip"]       | "", sizeof(config.load_meter_ip));
        strlcpy(config.load_meter_username, doc["load_meter_username"] | "", sizeof(config.load_meter_username));
        if (!doc["load_meter_password"].isNull())
            strlcpy(config.load_meter_password, doc["load_meter_password"], sizeof(config.load_meter_password));

        // Auth
        config.auth.enabled = doc["auth_enabled"] | false;
        strlcpy(config.auth.username, doc["auth_username"] | "admin", sizeof(config.auth.username));
        if (!doc["auth_password"].isNull()) {
            strlcpy(config.auth.password, doc["auth_password"], sizeof(config.auth.password));
        }

        // DuckDNS
        config.duckdns.enabled = doc["duckdns_enabled"] | false;
        strlcpy(config.duckdns.subdomain, doc["duckdns_subdomain"] | "", sizeof(config.duckdns.subdomain));
        if (!doc["duckdns_token"].isNull()) {
            strlcpy(config.duckdns.token, doc["duckdns_token"], sizeof(config.duckdns.token));
        }
        config.duckdns.interval_min = doc["duckdns_interval_min"] | 5;

        // Thresholds
        config.excess_power_threshold_w = doc["excess_power_threshold_w"] | 100.0f;
        config.hysteresis_w = doc["hysteresis_w"] | 50.0f;
        config.min_battery_soc = doc["min_battery_soc"] | 0.0f;
        
        // Battery Priority Mode
        config.battery_priority_mode = doc["battery_priority_mode"] | true;
        config.battery_discharge_threshold_w = doc["battery_discharge_threshold_w"] | 50.0f;

        // Min Temperature Safety
        config.min_temp_enabled = doc["min_temp_enabled"] | false;
        config.min_temp_water = doc["min_temp_water"] | 45.0f;
        config.min_temp_hysteresis = doc["min_temp_hysteresis"] | 3.0f;
        config.min_temp_pwm = doc["min_temp_pwm"] | 255;
        config.min_temp_override_all = doc["min_temp_override_all"] | true;
        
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
        config.boost_duty_pct = doc["boost_duty_pct"] | 80;
        config.boost_duration_min = doc["boost_duration_min"] | 60;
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
            // Never report success without persisting.
            // On rapid consecutive saves, persist to SPIFFS immediately
            // and skip NVS for this cycle to reduce write pressure.
            bool spiffs_ok = saveToSPIFFS(config);
            if (!spiffs_ok) {
                Serial.println("[CONFIG] ERROR: rate-limited SPIFFS save failed");
            }
            return spiffs_ok;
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
        doc["ui_theme"] = config.ui_theme;
        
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
        doc["shelly_pro_3em_ip"] = config.shelly_pro_3em.ip;
        doc["shelly_pro_3em_enabled"] = config.shelly_pro_3em.enabled;
        doc["shelly_pro_3em_phase_mode"] = static_cast<int>(config.shelly_pro_3em.phase_mode);
        doc["shelly_pro_3em_diverter_phase"] = config.shelly_pro_3em.diverter_phase;
        doc["shelly_pro_3em_diverter_phase_max_w"] = config.shelly_pro_3em.diverter_phase_max_w;
        doc["shelly_pro_3em_phase_protection"] = config.shelly_pro_3em.phase_protection_enabled;
        doc["pwm_mode"] = static_cast<int>(config.pwm.mode);
        doc["pwm_manual_duty"] = config.pwm.manual_duty;
        doc["pwm_max_duty"] = config.pwm.max_duty;
        doc["pwm_rated_load_w"] = config.pwm.rated_load_w;
        doc["max_import_power_w"] = config.pwm.max_grid_power_w;
        doc["pwm_frequency"] = config.pwm.frequency;

        // Cascade multi-channel (v1.2.0+)
        doc["pwm_cascade_enabled"] = config.pwm.cascade_enabled;
        JsonArray pwm_channels = doc["pwm_channels"].to<JsonArray>();
        for (uint8_t i = 0; i < 4; i++) {
            JsonObject c = pwm_channels.add<JsonObject>();
            c["enabled"] = config.pwm.channels[i].enabled;
            c["name"] = config.pwm.channels[i].name;
            c["rated_load_w"] = config.pwm.channels[i].rated_load_w;
            c["max_duty"] = config.pwm.channels[i].max_duty;
            c["min_duty"] = config.pwm.channels[i].min_duty;
            c["order"] = config.pwm.channels[i].order;
            c["spillover_on_pct"] = config.pwm.channels[i].spillover_on_pct;
            c["spillover_off_pct"] = config.pwm.channels[i].spillover_off_pct;
            // v1.4.0 per-channel mode
            c["ch_mode"] = static_cast<int>(config.pwm.channels[i].mode);
            c["ch_manual_duty"] = config.pwm.channels[i].manual_duty;
            c["auto_start_ch"]  = config.pwm.channels[i].auto_start_ch;
            c["auto_start_pct"] = config.pwm.channels[i].auto_start_pct;
            c["boost_duration_min"] = config.pwm.channels[i].boost_duration_min;
            c["boost_duty"] = config.pwm.channels[i].boost_duty;
            // v1.3.0 per-channel temperature control
            c["temp_sensor_role"] = config.pwm.channels[i].temp_sensor_role;
            c["temp_min_enabled"] = config.pwm.channels[i].temp_min_enabled;
            c["temp_min_C"] = config.pwm.channels[i].temp_min_C;
            c["temp_min_duty"] = config.pwm.channels[i].temp_min_duty;
            c["temp_max_enabled"] = config.pwm.channels[i].temp_max_enabled;
            c["temp_max_C"] = config.pwm.channels[i].temp_max_C;
            c["temp_hysteresis_C"] = config.pwm.channels[i].temp_hysteresis_C;
            // v1.3.0 banda AUTO/MANUAL por canal
            c["auto_band_enabled"]   = config.pwm.channels[i].auto_band_enabled;
            c["auto_band_min_C"]     = config.pwm.channels[i].auto_band_min_C;
            c["auto_band_max_C"]     = config.pwm.channels[i].auto_band_max_C;
            c["manual_band_enabled"] = config.pwm.channels[i].manual_band_enabled;
            c["manual_band_min_C"]   = config.pwm.channels[i].manual_band_min_C;
            c["manual_band_max_C"]   = config.pwm.channels[i].manual_band_max_C;
        }

        doc["display_timeout_s"] = config.display_timeout_s;
        doc["boost_duty_pct"] = config.boost_duty_pct;
        doc["boost_duration_min"] = config.boost_duration_min;
        
        // Sensors
        JsonObject sensors = doc["sensors"].to<JsonObject>();
        sensors["water_id"] = config.sensors.water_id;
        sensors["triac_id"] = config.sensors.triac_id;
        sensors["env_id"] = config.sensors.env_id;
        sensors["extra_id"] = config.sensors.extra_id;
        sensors["extra_name"] = config.sensors.extra_name;
        sensors["extra2_id"] = config.sensors.extra2_id;
        sensors["extra2_name"] = config.sensors.extra2_name;
        sensors["extra3_id"] = config.sensors.extra3_id;
        sensors["extra3_name"] = config.sensors.extra3_name;
        sensors["extra4_id"] = config.sensors.extra4_id;
        sensors["extra4_name"] = config.sensors.extra4_name;
        sensors["extra5_id"] = config.sensors.extra5_id;
        sensors["extra5_name"] = config.sensors.extra5_name;
        sensors["env_name"] = config.sensors.env_name;
        sensors["one_wire_pin"] = config.sensors.one_wire_pin;
        sensors["triac_max_temp"] = config.sensors.triac_max_temp;

        doc["inversor_enabled"] = config.inversor.enabled;
        doc["inversor_slave_id"] = config.inversor.slave_id;
        
        // Modular Source (PRIMARY)
        JsonObject source = doc["source"].to<JsonObject>();
        saveSourceToJson(source, config.source);

        // Secondary PV sources (PRO)
        doc["source_pv1_enabled"] = config.source_pv1_enabled;
        doc["source_pv2_enabled"] = config.source_pv2_enabled;
        JsonObject source_pv1 = doc["source_pv1"].to<JsonObject>();
        saveSourceToJson(source_pv1, config.source_pv1);
        JsonObject source_pv2 = doc["source_pv2"].to<JsonObject>();
        saveSourceToJson(source_pv2, config.source_pv2);

        // AC-coupled battery source (PRO)
        doc["source_battery_enabled"] = config.source_battery_enabled;
        JsonObject source_battery = doc["source_battery"].to<JsonObject>();
        saveSourceToJson(source_battery, config.source_battery);

        // Load Meter (PRO) — medidor externo em série com o diverter
        doc["load_meter_enabled"]  = config.load_meter_enabled;
        doc["load_meter_ip"]       = config.load_meter_ip;
        doc["load_meter_username"] = config.load_meter_username;
        doc["load_meter_password"] = config.load_meter_password;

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

        // DuckDNS
        doc["duckdns_enabled"] = config.duckdns.enabled;
        doc["duckdns_subdomain"] = config.duckdns.subdomain;
        doc["duckdns_token"] = config.duckdns.token;
        doc["duckdns_interval_min"] = config.duckdns.interval_min;

        doc["excess_power_threshold_w"] = config.excess_power_threshold_w;
        doc["hysteresis_w"] = config.hysteresis_w;
        doc["min_battery_soc"] = config.min_battery_soc;
        
        // Battery Priority Mode
        doc["battery_priority_mode"] = config.battery_priority_mode;
        doc["battery_discharge_threshold_w"] = config.battery_discharge_threshold_w;

        // Min Temperature Safety
        doc["min_temp_enabled"] = config.min_temp_enabled;
        doc["min_temp_water"] = config.min_temp_water;
        doc["min_temp_hysteresis"] = config.min_temp_hysteresis;
        doc["min_temp_pwm"] = config.min_temp_pwm;
        doc["min_temp_override_all"] = config.min_temp_override_all;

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
