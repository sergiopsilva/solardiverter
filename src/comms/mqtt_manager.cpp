#include "comms/mqtt_manager.h"
#include "logger.h"
#include "version.h"
#include <ArduinoJson.h>

#define TAG "MQTT"

// Instância estática para callback
MQTTManager* MQTTManager::instance_ = nullptr;

// Config global do firmware (para a task MQTT publicar o estado vivo)
extern SystemConfig g_config;

MQTTManager::MQTTManager() : mqtt_client_(wifi_client_) {
    instance_ = this;
}

void MQTTManager::init(const MQTTConfig& config, const char* device_name) {
    config_ = config;

    // Gerar device_id único baseado no MAC
    uint64_t mac = ESP.getEfuseMac();
    snprintf(device_id_, sizeof(device_id_), "%06x", (uint32_t)(mac & 0xFFFFFF));

    // Guardar nome do dispositivo
    strlcpy(device_name_, device_name, sizeof(device_name_));
    if (strlen(device_name_) == 0) {
        snprintf(device_name_, sizeof(device_name_), "SolarDiverter %s", device_id_);
    }

    // Definir tópico base
    snprintf(base_topic_, sizeof(base_topic_), "solardiverter/%s", device_id_);

    // Configurar servidor MQTT
    mqtt_client_.setServer(config_.broker, config_.port);
    mqtt_client_.setBufferSize(2048);  // Prevê colisão RX/TX (state JSON ~700 bytes + topic)
    // Timeouts curtos: cada operação bloqueante (TCP connect, CONNACK, leitura de
    // pacotes, escrita) fica limitada a ~3s. Sem isto, uma ligação "morta" ou um
    // broker inacessível bloqueia a task durante 15-30s (default do PubSubClient),
    // o que antes parava o loop principal (sensores, controlo de carga, HTTP) e
    // podia disparar o watchdog de 60s → reboot → LWT "offline" → entidades
    // "indisponíveis" no Home Assistant.
    mqtt_client_.setSocketTimeout(3);
    mqtt_client_.setKeepAlive(15);
    wifi_client_.setTimeout(3);  // Limita também DNS + TCP connect (WiFiClient)
    mqtt_client_.setCallback(mqttCallback);

    // Marcar config já aplicada para a task não re-inicializar desnecessariamente
    task_config_hash_ = configHash();

    LOGI(TAG, "Initialized. Broker: %s:%d, Device: %s", config_.broker, config_.port, device_id_);
}

uint32_t MQTTManager::configHash() {
    uint32_t h = 0;
    for (const char* p = g_config.mqtt.broker; *p; p++) h = h * 31 + *p;
    h = h * 31 + g_config.mqtt.port;
    for (const char* p = g_config.mqtt.username; *p; p++) h = h * 31 + *p;
    for (const char* p = g_config.mqtt.password; *p; p++) h = h * 31 + *p;
    h = h * 31 + (g_config.mqtt.enabled ? 1 : 0);
    for (const char* p = g_config.device_name; *p; p++) h = h * 31 + *p;
    return h;
}

// ============================================================================
// TASK MQTT DEDICADA (core 0)
// Todo o acesso ao mqtt_client_ acontece AQUI (task única) — sem races com o
// loop principal. O loop principal só lê isConnected() (1 byte) e inicia a task.
// A task também deteta mudanças de config (broker/credenciais/enable) via hash
// e re-inicializa em segurança, sem nunca bloquear sensores/controlo/HTTP.
// ============================================================================
void MQTTManager::mqttTaskFn(void* param) {
    MQTTManager* self = static_cast<MQTTManager*>(param);
    while (true) {
        // Sincronizar enable flag (activar/desactivar via web em runtime)
        if (g_config.mqtt.enabled != self->config_.enabled) {
            self->config_.enabled = g_config.mqtt.enabled;
            if (!self->config_.enabled && self->mqtt_client_.connected()) {
                self->mqtt_client_.disconnect();
                self->discovery_published_ = false;
                LOGI(TAG, "MQTT disabled via config. Disconnected.");
            }
        }

        if (self->config_.enabled) {
            // Detetar mudança de broker/porta/credenciais → re-init seguro
            // (apenas esta task mexe no mqtt_client_, por isso é seguro aqui)
            uint32_t h = self->configHash();
            if (h != self->task_config_hash_) {
                self->task_config_hash_ = h;
                self->mqtt_client_.disconnect();  // largar broker antigo
                self->discovery_published_ = false;
                self->init(g_config.mqtt, g_config.device_name);
                LOGI(TAG, "MQTT config changed. Re-initialized.");
            }

            self->update();

            if (self->mqtt_client_.connected()) {
                // Publicar estado vivo (throttle interno de 2s em publishState)
                self->publishState(g_system_state, g_config);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void MQTTManager::startTask() {
    if (task_handle_ != nullptr) return;
    LOGI(TAG, "Starting dedicated MQTT task (core 0)");
    BaseType_t rc = xTaskCreatePinnedToCore(mqttTaskFn, "mqtt", 8192, this, 2, &task_handle_, 0);
    if (rc != pdPASS) {
        task_handle_ = nullptr;
        LOGE(TAG, "Failed to create MQTT task (rc=%d)", rc);
    }
}

void MQTTManager::stopTask() {
    if (task_handle_ == nullptr) return;
    vTaskDelete(task_handle_);
    task_handle_ = nullptr;
}

// Função estática para reconectar
void MQTTManager::staticReconnect() {
    if (instance_) {
        instance_->reconnect();
    }
}

void MQTTManager::reconnect() {
    if (WiFi.status() != WL_CONNECTED || !config_.enabled) {
        return;
    }

    if (mqtt_client_.connected()) {
        return;
    }

    // Evitar tentativas muito frequentes
    if (millis() - last_reconnect_ms_ < 5000) {
        return;
    }
    last_reconnect_ms_ = millis();

    LOGI(TAG, "Attempting MQTT connection...");

    char client_id[32];
    snprintf(client_id, sizeof(client_id), "solardiverter-%s", device_id_);

    char avail_topic[64];
    snprintf(avail_topic, sizeof(avail_topic), "%s/availability", base_topic_);

    bool connected = false;
    // Evitar travamento: se username está vazio, conecta sem autenticação
    if (strlen(config_.username) > 0) {
        connected = mqtt_client_.connect(client_id, config_.username, config_.password, 
                                       avail_topic, 0, true, "offline");
    } else {
        connected = mqtt_client_.connect(client_id, avail_topic, 0, true, "offline");
    }

    if (connected) {
        LOGI(TAG, "Connected to MQTT broker");
        
        // Publicar disponibilidade        
        publish(avail_topic, "online", true);
        
        // Subscrever aos comandos
        char cmd_topic[64];
        snprintf(cmd_topic, sizeof(cmd_topic), "%s/+/set", base_topic_);
        subscribe(cmd_topic);
        
        discovery_published_ = false;
        pending_state_publish_ = true;  // Publicar estado imediatamente após ligar
    } else {
        LOGE(TAG, "Failed to connect to MQTT broker, rc=%d", mqtt_client_.state());
    }
}

void MQTTManager::mqttCallback(char* topic, byte* payload, unsigned int length) {
    if (instance_ == nullptr || instance_->command_callback_ == nullptr) return;
    
    // Converter payload para string
    char message[128];
    size_t len = min((size_t)length, sizeof(message) - 1);
    memcpy(message, payload, len);
    message[len] = '\0';
    
    LOGI(TAG, "Received: %s = %s", topic, message);
    
    // Extrair comando do tópico (último segmento antes de /set)
    String topicStr = String(topic);
    int setPos = topicStr.lastIndexOf("/set");
    if (setPos > 0) {
        int lastSlash = topicStr.lastIndexOf("/", setPos - 1);
        if (lastSlash > 0) {
            String command = topicStr.substring(lastSlash + 1, setPos);
            instance_->command_callback_(command.c_str(), message);
            // Atrasar publish de estado ~100ms para o TCP terminar o pacote RX.
            // Publicar imediatamente causava colisão RX/TX → disconnect → LWT offline.
            instance_->pending_state_publish_ = true;
            instance_->pending_publish_after_ms_ = millis() + 100;
        }
    }
}

bool MQTTManager::connect() {
    if (!config_.enabled) {
        return false;
    }
    reconnect();
    return mqtt_client_.connected();
}

void MQTTManager::update() {
    if (!config_.enabled) {
        return;
    }
    
    // Manter conexão
    if (!mqtt_client_.connected()) {
        reconnect();
    } else {
        mqtt_client_.loop();
        
        // Publicar discovery se não foi publicado ainda
        if (!discovery_published_) {
            publishHomeAssistantDiscovery();
            discovery_published_ = true;
        }
    }
}

bool MQTTManager::publish(const char* topic, const char* payload, bool retained) {
    if (!mqtt_client_.connected()) {
        return false;
    }
    return mqtt_client_.publish(topic, payload, retained);
}

bool MQTTManager::subscribe(const char* topic) {
    if (!mqtt_client_.connected()) {
        return false;
    }
    LOGI(TAG, "Subscribing to: %s", topic);
    return mqtt_client_.subscribe(topic);
}

void MQTTManager::publishDeviceInfo(String& json) {
    // Informação do dispositivo para Home Assistant
    json += "\"dev\":{";
    json += "\"ids\":[\"solardiverter_"; json += device_id_; json += "\"],";
    json += "\"name\":\""; json += device_name_; json += "\",";
    json += "\"mf\":\"SolarDiverter\",";
    json += "\"mdl\":\"ESP32 v2\",";
    json += "\"sw\":\"" ; json += SOLARDIVERTER_VERSION; json += "\",";
    json += "\"cu\":\"http://"; json += WiFi.localIP().toString(); json += "/\"";
    json += "}";
}

void MQTTManager::publishDiscoverySensor(const char* name, const char* id, const char* unit, 
                                          const char* device_class, const char* icon, const char* value_template) {
    char topic[128];
    snprintf(topic, sizeof(topic), "homeassistant/sensor/solardiverter_%s/%s/config", device_id_, id);
    
    String json = "{";
    json += "\"name\":\""; json += name; json += "\",";
    json += "\"uniq_id\":\"solardiverter_"; json += device_id_; json += "_"; json += id; json += "\",";
    json += "\"stat_t\":\""; json += base_topic_; json += "/state\",";
    json += "\"val_tpl\":\""; json += value_template; json += "\",";
    if (unit && strlen(unit) > 0) {
        json += "\"unit_of_meas\":\""; json += unit; json += "\",";
    }
    if (device_class && strlen(device_class) > 0) {
        json += "\"dev_cla\":\""; json += device_class; json += "\",";
        json += "\"stat_cla\":\"measurement\",";
    }
    if (icon && strlen(icon) > 0) {
        json += "\"ic\":\""; json += icon; json += "\",";
    }
    json += "\"avty_t\":\""; json += base_topic_; json += "/availability\",";
    publishDeviceInfo(json);
    json += "}";
    
    publish(topic, json.c_str(), true);
}

void MQTTManager::publishDiscoveryBinarySensor(const char* name, const char* id, const char* device_class, const char* value_template) {
    char topic[128];
    snprintf(topic, sizeof(topic), "homeassistant/binary_sensor/solardiverter_%s/%s/config", device_id_, id);
    
    String json = "{";
    json += "\"name\":\""; json += name; json += "\",";
    json += "\"uniq_id\":\"solardiverter_"; json += device_id_; json += "_"; json += id; json += "\",";
    json += "\"stat_t\":\""; json += base_topic_; json += "/state\",";
    json += "\"val_tpl\":\""; json += value_template; json += "\",";
    json += "\"pl_on\":\"true\",\"pl_off\":\"false\",";
    if (device_class && strlen(device_class) > 0) {
        json += "\"dev_cla\":\""; json += device_class; json += "\",";
    }
    json += "\"avty_t\":\""; json += base_topic_; json += "/availability\",";
    publishDeviceInfo(json);
    json += "}";
    
    publish(topic, json.c_str(), true);
}

void MQTTManager::publishDiscoverySelect(const char* name, const char* id, const char* icon, const char* options[], int num_options) {
    char topic[128];
    snprintf(topic, sizeof(topic), "homeassistant/select/solardiverter_%s/%s/config", device_id_, id);
    
    String json = "{";
    json += "\"name\":\""; json += name; json += "\",";
    json += "\"uniq_id\":\"solardiverter_"; json += device_id_; json += "_"; json += id; json += "\",";
    json += "\"stat_t\":\""; json += base_topic_; json += "/state\",";
    json += "\"cmd_t\":\""; json += base_topic_; json += "/"; json += id; json += "/set\",";
    json += "\"val_tpl\":\"{{ value_json."; json += id; json += " }}\",";
    if (icon && strlen(icon) > 0) {
        json += "\"ic\":\""; json += icon; json += "\",";
    }
    json += "\"options\":[";
    for (int i = 0; i < num_options; i++) {
        if (i > 0) json += ",";
        json += "\""; json += options[i]; json += "\"";
    }
    json += "],";
    json += "\"avty_t\":\""; json += base_topic_; json += "/availability\",";
    publishDeviceInfo(json);
    json += "}";
    
    publish(topic, json.c_str(), true);
}

void MQTTManager::publishDiscoveryNumber(const char* name, const char* id, const char* unit, float min, float max, float step, const char* icon) {
    char topic[128];
    snprintf(topic, sizeof(topic), "homeassistant/number/solardiverter_%s/%s/config", device_id_, id);
    
    String json = "{";
    json += "\"name\":\""; json += name; json += "\",";
    json += "\"uniq_id\":\"solardiverter_"; json += device_id_; json += "_"; json += id; json += "\",";
    json += "\"stat_t\":\""; json += base_topic_; json += "/state\",";
    json += "\"cmd_t\":\""; json += base_topic_; json += "/"; json += id; json += "/set\",";
    json += "\"val_tpl\":\"{{ value_json."; json += id; json += " }}\",";
    if (unit && strlen(unit) > 0) {
        json += "\"unit_of_meas\":\""; json += unit; json += "\",";
    }
    json += "\"min\":"; json += String(min, 0); json += ",";
    json += "\"max\":"; json += String(max, 0); json += ",";
    json += "\"step\":"; json += String(step, 0); json += ",";
    if (icon && strlen(icon) > 0) {
        json += "\"ic\":\""; json += icon; json += "\",";
    }
    json += "\"avty_t\":\""; json += base_topic_; json += "/availability\",";
    publishDeviceInfo(json);
    json += "}";
    
    publish(topic, json.c_str(), true);
}

void MQTTManager::publishHomeAssistantDiscovery() {
    LOGI(TAG, "Publishing Home Assistant Discovery...");
    
    // === SENSORES DE ENERGIA ===
    publishDiscoverySensor("Solar Power", "solar_power", "W", "power", "mdi:solar-power", "{{ value_json.solar_power }}");
    publishDiscoverySensor("Grid Power", "grid_power", "W", "power", "mdi:transmission-tower", "{{ value_json.grid_power }}");
    publishDiscoverySensor("Excess Power", "excess_power", "W", "power", "mdi:lightning-bolt", "{{ value_json.excess_power }}");
    publishDiscoverySensor("House Power", "house_power", "W", "power", "mdi:home-lightning-bolt", "{{ value_json.house_power }}");
    publishDiscoverySensor("Battery SOC", "battery_soc", "%", "battery", "mdi:battery", "{{ value_json.battery_soc }}");
    publishDiscoverySensor("Battery Power", "battery_power", "W", "power", "mdi:battery-charging", "{{ value_json.battery_power }}");
    
    // === SENSORES DE TEMPERATURA ===
    publishDiscoverySensor("Water Temperature", "temp_water", "°C", "temperature", "mdi:thermometer-water", "{{ value_json.temp_water }}");
    publishDiscoverySensor("TRIAC Temperature", "temp_triac", "°C", "temperature", "mdi:thermometer", "{{ value_json.temp_triac }}");
    publishDiscoverySensor("Environment Temperature", "temp_env", "°C", "temperature", "mdi:thermometer-lines", "{{ value_json.temp_env }}");
    publishDiscoverySensor("Extra Temperature", "temp_extra", "°C", "temperature", "mdi:thermometer-plus", "{{ value_json.temp_extra }}");
    
    // === PWM ===
    publishDiscoverySensor("PWM Duty", "pwm_duty", "%", nullptr, "mdi:gauge", "{{ value_json.pwm_duty }}");
    
    // === CONTROLES ===
    const char* mode_options[] = {"OFF", "AUTO", "MANUAL"};
    publishDiscoverySelect("Operation Mode", "mode", "mdi:toggle-switch", mode_options, 3);
    
    publishDiscoveryNumber("Manual PWM", "manual_duty", "%", 0, 100, 1, "mdi:percent");
    publishDiscoveryNumber("Max PWM Limit", "max_duty", "%", 0, 100, 1, "mdi:speedometer");
    
    // === UPTIME & IP ===
    publishDiscoverySensor("Uptime", "uptime_formatted", nullptr, nullptr, "mdi:timer-outline", "{{ value_json.uptime_formatted }}");
    publishDiscoverySensor("IP Address", "ip_address", nullptr, nullptr, "mdi:ip-network", "{{ value_json.ip_address }}");
    
    // === BINARY SENSORS ===
    publishDiscoveryBinarySensor("Schedule Active", "schedule_active", nullptr, "{{ value_json.schedule_active }}");
    
    LOGI(TAG, "Discovery published successfully");
}

void MQTTManager::publishState(const SystemState& state, const SystemConfig& config) {
    if (!mqtt_client_.connected()) return;
    
    // Limitar frequência de publicação (2s) para reduzir fragmentação heap.
    // Bypass do throttle se acabámos de receber um comando ou de ligar —
    // para o Home Assistant refletir o estado real o mais rápido possível.
    if (!pending_state_publish_ && (millis() - last_state_publish_ms_) < 2000) return;
    if (pending_state_publish_ && millis() < pending_publish_after_ms_) return;
    pending_state_publish_ = false;
    last_state_publish_ms_ = millis();
    
    // Calcular valores derivados
    float house_power = state.power.solar_production_w + state.power.grid_power_w - state.power.battery_power_w;
    if (house_power < 0) house_power = 0;
    
    uint8_t duty_pct = (state.pwm_duty * 100) / 255;
    uint8_t manual_duty_pct = (config.pwm.manual_duty * 100) / 255;
    uint8_t max_duty_pct = (config.pwm.max_duty * 100) / 255;
    
    const char* mode_str = "OFF";
    if (config.pwm.mode == LoadMode::AUTO) mode_str = "AUTO";
    else if (config.pwm.mode == LoadMode::MANUAL) mode_str = "MANUAL";
    
    // Construir JSON de estado
    JsonDocument doc;
    doc["solar_power"] = state.power.solar_production_w;
    doc["grid_power"] = state.power.grid_power_w;
    doc["excess_power"] = state.power.excess_power_w;
    doc["house_power"] = house_power;
    doc["house_power_type"] = "calculado";
    doc["battery_soc"] = String(state.power.battery_soc, 1);
    // Battery: + = charge (inverter→battery), - = discharge (battery→inverter)
    doc["battery_power"] = state.power.battery_power_w;

    // Temperaturas: só enviar se válido E sem erro de sensor
    // Se sensor em erro, não publicar (HA mostra "unavailable")
    if (!state.sensors.water_sensor_error && !isnan(state.sensors.temp_water) && state.sensors.temp_water > -100.0f && state.sensors.temp_water != 0.0f)
        doc["temp_water"] = String(state.sensors.temp_water, 1);
    if (!state.sensors.triac_sensor_error && !isnan(state.sensors.temp_triac) && state.sensors.temp_triac > -100.0f && state.sensors.temp_triac != 0.0f)
        doc["temp_triac"] = String(state.sensors.temp_triac, 1);
    if (!state.sensors.env_sensor_error && !isnan(state.sensors.temp_env) && state.sensors.temp_env > -100.0f && state.sensors.temp_env != 0.0f)
        doc["temp_env"] = String(state.sensors.temp_env, 1);
    if (!state.sensors.extra_sensor_error && !isnan(state.sensors.temp_extra) && state.sensors.temp_extra > -100.0f && state.sensors.temp_extra != 0.0f)
        doc["temp_extra"] = String(state.sensors.temp_extra, 1);

    doc["pwm_duty"] = duty_pct;
    doc["mode"] = mode_str;
    doc["manual_duty"] = manual_duty_pct;
    doc["max_duty"] = max_duty_pct;
    
    // Uptime formatado (apenas)
    unsigned long uptime_sec = state.uptime_ms / 1000;
    unsigned int days = uptime_sec / 86400;
    unsigned int hours = (uptime_sec % 86400) / 3600;
    unsigned int minutes = (uptime_sec % 3600) / 60;
    unsigned int seconds = uptime_sec % 60;
    char uptime_str[32];
    snprintf(uptime_str, sizeof(uptime_str), "%ud %uh %um %us", days, hours, minutes, seconds);
    doc["uptime_formatted"] = uptime_str;
    
    doc["ip_address"] = WiFi.localIP().toString();
    doc["schedule_active"] = state.schedule_active;

    char state_topic[64];
    snprintf(state_topic, sizeof(state_topic), "%s/state", base_topic_);

    String payload;
    serializeJson(doc, payload);
    publish(state_topic, payload.c_str(), false);
}