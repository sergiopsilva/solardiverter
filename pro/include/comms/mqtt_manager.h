#ifndef MQTT_MANAGER_H
#define MQTT_MANAGER_H

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include "config.h"
#include "system_state.h"

/**
 * @file mqtt_manager.h
 * @brief Gestão de MQTT com Home Assistant Auto-Discovery
 */

// Callback para comandos recebidos
typedef void (*MQTTCommandCallback)(const char* command, const char* payload);

class MQTTManager {
public:
    MQTTManager();
    ~MQTTManager() = default;
    
    /**
     * Inicializa o cliente MQTT
     */
    void init(const MQTTConfig& config, const char* device_name);
    
    /**
     * Conecta ao broker MQTT
     */
    bool connect();
    
    /**
     * Atualiza estado de conexão e processa mensagens
     */
    void update();
    
    /**
     * Verifica se está conectado
     */
    bool isConnected() { return mqtt_client_.connected(); }
    
    /**
     * Publica mensagem
     */
    bool publish(const char* topic, const char* payload, bool retained = false);
    
    /**
     * Subscreve a tópico
     */
    bool subscribe(const char* topic);
    
    /**
     * Define callback para comandos
     */
    void setCommandCallback(MQTTCommandCallback cb) { command_callback_ = cb; }
    
    /**
     * Publica estado completo para Home Assistant
     */
    void publishState(const SystemState& state, const SystemConfig& config);
    
    /**
     * Publica configurações de Auto-Discovery para Home Assistant
     */
    void publishHomeAssistantDiscovery();
    
    /**
     * Obtém o ID único do dispositivo
     */
    const char* getDeviceId() const { return device_id_; }

private:
    PubSubClient mqtt_client_;
    WiFiClient wifi_client_;
    MQTTConfig config_;
    uint32_t last_reconnect_ms_ = 0;
    uint32_t last_state_publish_ms_ = 0;
    bool discovery_published_ = false;
    
    char device_id_[16];      // ID único baseado no MAC
    char device_name_[32];    // Nome amigável
    char base_topic_[48];     // Tópico base: solardiverter/<device_id>
    
    MQTTCommandCallback command_callback_ = nullptr;
    bool pending_state_publish_ = false;  // Force state publish after command or reconnect
    uint32_t pending_publish_after_ms_ = 0; // Minimum time before publishing (prevents RX/TX collision)
    
    // Métodos privados
    void publishDiscoverySensor(const char* name, const char* id, const char* unit, 
                                const char* device_class, const char* icon, const char* value_template);
    void publishDiscoveryDiagSensor(const char* name, const char* id, const char* unit, 
                                    const char* device_class, const char* icon, const char* value_template);
    void publishDiscoverySensorInternal(const char* name, const char* id, const char* unit, 
                                        const char* device_class, const char* icon, const char* value_template, bool diagnostic);
    void publishDiscoveryBinarySensor(const char* name, const char* id, const char* device_class, const char* value_template);
    void publishDiscoverySelect(const char* name, const char* id, const char* icon, const char* options[], int num_options);
    void publishDiscoveryNumber(const char* name, const char* id, const char* unit, float min, float max, float step, const char* icon);
    void publishDiscoverySwitch(const char* name, const char* id, const char* icon, const char* value_template);
    void publishDeviceInfo(String& json);
    
    static void mqttCallback(char* topic, byte* payload, unsigned int length);
    void reconnect();
    static void staticReconnect();
    static MQTTManager* instance_;
};

#endif // MQTT_MANAGER_H
