#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

/**
 * @file config.h
 * @brief Estruturas de configuração do sistema SolarDiverter
 */

// Modos de operação
enum class OperationMode {
    SAFE_MODE = 0,      // LED piscante, só permite reconfiguração
    NORMAL = 1,         // Funcionamento normal
    SETUP = 2           // Modo de configuração WiFi (AP)
};

// Estrutura de configuração WiFi
struct WiFiConfig {
    char ssid[32] = "";
    char password[64] = "";
    char ssid_backup[32] = "";      // Rede de backup
    char password_backup[64] = "";  // Password de backup
    uint32_t timeout_ms = 20000;  // 20s timeout para conexão WiFi
    
    // Configurações IP e DHCP
    bool dhcp = true;
    char static_ip[16] = "192.168.1.1";
    char gateway[16] = "192.168.1.1";
    char subnet[16] = "255.255.255.0";
    char dns1[16] = "192.168.1.1";
    char dns2[16] = "8.8.8.8";
};

// Estrutura de configuração MQTT
struct MQTTConfig {
    char broker[64] = "";
    uint16_t port = 1883;
    char username[32] = "";
    char password[64] = "";
    bool enabled = false;
};

// Estrutura de configuração Shelly EM
struct ShellyEMConfig {
    char ip[16] = "";
    uint16_t port = 80;
    bool enabled = false; // Desativado por default - utilizador deve configurar
    uint32_t poll_interval_ms = 1000; // Polling mais rápido (1s)
};

// Modos de cálculo do excedente para medidores trifásicos
enum class PhaseCalcMode {
    TOTAL = 0,      // Soma das 3 fases (padrão PT - saldo entre fases)
    PHASE_1 = 1,    // Apenas fase L1
    PHASE_2 = 2,    // Apenas fase L2
    PHASE_3 = 3,    // Apenas fase L3
    AVERAGE = 4     // Média das 3 fases
};

// Estrutura de configuração Shelly 3EM
struct Shelly3EMConfig {
    char ip[16] = "";
    uint16_t port = 80;
    bool enabled = false;
    uint32_t poll_interval_ms = 5000;
    
    // Camada 1: Cálculo do excedente "económico"
    PhaseCalcMode phase_mode = PhaseCalcMode::TOTAL;  // 0=TOTAL, 1-3=FASE_X, 4=MÉDIA
    
    // Camada 2: Proteção da fase do diverter
    uint8_t diverter_phase = 1;           // Fase onde está o diverter (1=L1, 2=L2, 3=L3)
    float diverter_phase_max_w = 3680.0f; // Potência máxima admissível na fase do diverter (ex: 16A x 230V = 3680W)
    bool phase_protection_enabled = false; // Ativar/desativar proteção de fase
};

// Estrutura de configuração inversor solar (Modbus)
struct InversorConfig {
    uint8_t slave_id = 1;
    uint32_t baud_rate = 9600;
    char tcp_ip[16] = "";
    uint16_t tcp_port = 502;
    bool enabled = false;
    uint32_t poll_interval_ms = 5000;
};

// Configuração Onofre HAN (Bridge HAN via HTTP)
struct OnofreHANConfig {
    char ip[16] = "";
    bool enabled = false;
};

// Tipos de fontes de dados
enum class DataSourceType {
    NONE = 0,
    SHELLY_EM = 1,
    SHELLY_3EM = 2,
    ONOFRE_HAN = 3,
    INVERTER_RTU = 4,
    INVERTER_TCP = 5
};

// Estruturas de Load Control
enum class LoadMode {
    OFF = 0,
    AUTO = 1,
    MANUAL = 2
};

// Estrutura de configuração de um canal PWM individual
struct PWMChannelConfig {
    bool enabled = false;          // Canal ativo
    uint8_t min_duty = 0;          // 0%
    uint8_t max_duty = 255;        // 100%
    uint32_t ramp_time_ms = 1000;  // tempo de rampa
    LoadMode mode = LoadMode::OFF; // Default OFF for safety
    uint8_t manual_duty = 0;
    float rated_load_w = 2000.0f;  // Potência nominal da carga
    float frequency = 10.0f;       // Frequência PWM (Hz) - independente por canal
    char name[16] = "";            // Nome do canal (ex: "Resistencia 1")
};

// Estrutura de configuração PWM (1 canal - versão LITE)
struct PWMConfig {
    // Configuração do canal único
    PWMChannelConfig channels[1];
    
    // Limite global de importação (Peak Shaving)
    float max_grid_power_w = 4000.0f;
    
    // Compatibilidade legacy (mapeados para canal 0)
    uint8_t min_duty = 0;
    uint8_t max_duty = 255;
    uint32_t ramp_time_ms = 1000;
    LoadMode mode = LoadMode::OFF;
    uint8_t manual_duty = 0;
    float rated_load_w = 2000.0f;
    float frequency = 10.0f;
    
    // Construtor para inicializar valores default
    PWMConfig() {
        // Canal 0 ativo por default
        channels[0].enabled = true;
        strncpy(channels[0].name, "Resistencia 1", sizeof(channels[0].name) - 1);
    }
};

// Configuração de Sensores de Temperatura
struct SensorConfig {
    char water_id[17] = "";     // Address HEX string (16 chars + null)
    char triac_id[17] = "";
    char env_id[17] = "";
    char extra_id[17] = "";      // Custom sensor address
    char extra_name[25] = "";    // Custom sensor name
    char extra2_id[17] = "";     // Sensor Extra 2 (desbloqueado com ativação LITE)
    char extra2_name[25] = "Extra 2";
    char extra3_id[17] = "";     // Sensor Extra 3 (desbloqueado com ativação LITE)
    char extra3_name[25] = "Extra 3";
    uint8_t one_wire_pin = 2;    // OneWire pin for DS18B20 sensors (2, 18, 19, 23)
    float triac_max_temp = 65.0f; // Max temp before safety cutoff
};

struct ScheduleConfig {
    bool enabled = false;
    uint8_t start_hour = 0;
    uint8_t start_min = 0;
    uint8_t end_hour = 0;
    uint8_t end_min = 0;
    uint8_t pwm_duty = 178; // Default ~70% (178/255)
    float temp_min = 45.0f; // Hysteresis Start
    float temp_max = 60.0f; // Cutoff
    uint8_t days = 0x7F;    // Bitmask: bit0=Dom, bit1=Seg, ..., bit6=Sab. 0x7F = todos os dias
    bool use_temp_sensor = true; // Se true, usa sonda temperatura para controlo
    bool use_auto_on_tmax = false; // Se true, liberta canal para AUTO quando T >= temp_max
    uint8_t channel_id = 0;     // Canal PWM alvo: 0=Canal1(Geral), 1=Canal2, 2=Canal3, 3=Canal4
};

// Estrutura de configuração modular de fonte de energia
struct EnergySourceConfig {
    char type[32] = "simulated";
    char profile_id[32] = "";   // ID do perfil seleccionado (ex: "goodwe_et", "huawei_sun2000")
    char ip[16] = "192.168.1.55";
    char username[32] = "admin"; // Para integrações HTTP (Solax, etc.)
    char password[64] = "";
    uint16_t port = 502;
    uint8_t modbus_id = 1;
    // Generic Modbus Fields
    uint16_t grid_reg = 0;      // Register address for Grid Power
    uint16_t pv_reg = 0;        // Register address for PV Power (0 if unused/same)
    uint16_t soc_reg = 0;       // Register address for Battery SOC (0 if unused)
    uint16_t batt_power_reg = 0; // Register address for Battery Power (0 if unused)
    float scale_factor = 1.0f;  // Multiplier (e.g. 0.1 for Deye)
    bool is_rtu_over_tcp = false; // For Deye/Waveshare adapters
    bool use_input_registers = false; // Use FC 0x04 (Input Registers) instead of FC 0x03 (Holding)
    bool use_32bit_registers = true; // Use 32-bit (2 regs) for power values (default for Sigenergy/GoodWe)
    bool swap_words = false; // Swap high/low words for 32-bit values (for Little Endian inverters)
    bool soc_scale_10 = true; // SOC value divided by 10 (Sigenergy=1000 for 100%), false for direct 0-100
    
    // Modbus RTU pins (for SDM120/DDS238 meters)
    int8_t rx_pin = 16;         // UART RX pin
    int8_t tx_pin = 17;         // UART TX pin
    int8_t de_pin = -1;         // RS485 DE/RE pin (-1 if not used)
    
    // MQTT Energy Source configuration
    char mqtt_broker[64] = "";
    uint16_t mqtt_port = 1883;
    char mqtt_user[32] = "";
    char mqtt_pass[64] = "";
    char mqtt_topic_grid[64] = "";      // Topic for grid power (required)
    char mqtt_topic_solar[64] = "";     // Topic for solar power (optional)
    char mqtt_topic_battery[64] = "";   // Topic for battery power (optional)
    char mqtt_topic_soc[64] = "";       // Topic for battery SOC (optional)
    
    // Battery sign inversion (for inverters with different conventions)
    bool invert_battery_sign = false;   // If true, battery_power is multiplied by -1

    // Phase configuration (for 3-phase systems, e.g. Victron)
    uint8_t phase_count = 1;        // 1=monofasico, 3=trifasico
    uint16_t grid_reg_l2 = 0;      // L2 grid power register (0 if unused)
    uint16_t grid_reg_l3 = 0;      // L3 grid power register (0 if unused)
    uint16_t load_reg = 0;          // House/load power register (e.g. Victron reg 817)
    uint16_t load_reg_l2 = 0;      // L2 house power register (0 if unused)
    uint16_t load_reg_l3 = 0;      // L3 house power register (0 if unused)
};

// Estrutura de autenticação HTTP
struct AuthConfig {
    bool enabled = false;
    char username[32] = "admin";
    char password[32] = "";
};

// Estrutura de configuração geral do sistema
struct SystemConfig {
    char device_name[32] = "SolarDiverter";
    OperationMode mode = OperationMode::NORMAL;
    AuthConfig auth;
    
    // Time & System
    char ntp_server[64] = "pool.ntp.org";
    char timezone[64] = "WET0WEST,M3.5.0/1,M10.5.0"; // Portugal
    char language[6] = "pt";               // UI language preference (pt,en,fr,es)
    uint32_t display_timeout_s = 180;          // Segundos para desligar ecrã
    
    // Schedules (4 slots)
    ScheduleConfig schedules[4];

    WiFiConfig wifi;
    MQTTConfig mqtt;
    EnergySourceConfig source; // Nova configuração modular
    SensorConfig sensors;      // Temerature Sensors Config
    
    // Configurações legadas (podem ser removidas gradualmente)
    ShellyEMConfig shelly_em;
    Shelly3EMConfig shelly_3em;
    InversorConfig inversor;
    OnofreHANConfig onofre_han;
    PWMConfig pwm;
    
    DataSourceType data_source = DataSourceType::SHELLY_EM;
    
    // Limiares de controlo
    float excess_power_threshold_w = 50.0f;   // Target grid export (0 = zero export)
    float hysteresis_w = 30.0f;               // Dead band to prevent oscillations
    float min_battery_soc = 0.0f;             // SOC mínimo da bateria (Default 0 para compatibilidade)

    // Controlo de banda de temperatura para modos AUTO e MANUAL
    // Quando ativo, limita o PWM com base na temperatura da água
    bool auto_temp_band_enabled = false;       // Ativa banda de temperatura para modo AUTO
    float auto_temp_min = 40.0f;               // Temp mínima - força PWM ON abaixo deste valor
    float auto_temp_max = 65.0f;               // Temp máxima - força PWM OFF acima deste valor
    
    bool manual_temp_band_enabled = false;     // Ativa banda de temperatura para modo MANUAL
    float manual_temp_min = 40.0f;             // Temp mínima - força PWM ON abaixo deste valor
    float manual_temp_max = 65.0f;             // Temp máxima - força PWM OFF acima deste valor

    // Segurança de temperatura mínima do termoacumulador (Legionella/Conforto)
    bool min_temp_enabled = false;            // Ativa/desativa segurança de temperatura mínima
    float min_temp_water = 45.0f;             // Temperatura mínima de segurança (editável)
    float min_temp_hysteresis = 3.0f;         // Histerese para segurança (editável)
    uint8_t min_temp_pwm = 255;               // PWM a usar quando ativa (editável, default 100%)

    // Modo de prioridade de bateria
    // Quando ativo, só desvia energia que iria para a rede, preservando o carregamento da bateria
    // Requer inversor híbrido com suporte a battery_power (Solax, FreeDS, MQTT)
    bool battery_priority_mode = false;
    float battery_discharge_threshold_w = 50.0f;  // Potência mínima de descarga para cortar PWM

    // Load Meter — Shelly Plug/1PM em série com a carga para leitura real
    bool load_meter_enabled = false;
    char load_meter_ip[16]       = "";
    char load_meter_username[32] = "";
    char load_meter_password[64] = "";
};

#endif // CONFIG_H
