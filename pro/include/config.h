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

// Estrutura de configuração Shelly Pro 3EM (Gen2/Gen3 - mesmas opções que Gen1)
struct ShellyPro3EMConfig {
    char ip[16] = "";
    uint16_t port = 80;
    bool enabled = false;
    uint32_t poll_interval_ms = 1000;  // Gen3 pode polling mais rápido (1s)
    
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
    MANUAL = 2,
    BOOST = 3   // Forçado ao máximo (max_duty) independentemente do excedente solar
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
    // --- Cascade (v1.2.0+) ---
    uint8_t order = 0;             // Posição na cascata (1..4, 0=auto-default por índice)
    uint8_t spillover_on_pct = 90; // % deste canal a partir da qual o seguinte começa
    uint8_t spillover_off_pct = 80;// histerese: seguinte só pára abaixo desta %
    // --- Per-channel AUTO activation threshold (v1.4.0+) ---
    uint8_t auto_start_ch  = 0;    // Canal de referência para o limiar (0..3, default=0)
    uint8_t auto_start_pct = 0;    // PWM% do canal de referência a partir do qual este canal actua em AUTO (0=sempre)
    // --- Per-channel BOOST timer (v1.4.0+) ---
    uint16_t boost_duration_min = 0; // Duração do BOOST em minutos (0=indefinido)
    uint8_t  boost_duty = 255;       // Duty do BOOST (0-255, independente do max_duty AUTO)
    // --- Per-channel temperature control (v1.3.0+) ---
    char temp_sensor_role[12] = ""; // "" / "water" / "triac" / "env" / "extra" / "extra2".."extra5"
    bool temp_min_enabled = false;  // Forçar PWM se temp < temp_min_C (Segurança Mínima)
    float temp_min_C = 40.0f;       // Limite mínimo (forçar)
    uint8_t temp_min_duty = 178;    // Duty quando força mínimo (~70%)
    bool temp_max_enabled = false;  // Cortar / excluir da cascata se temp >= temp_max_C
    float temp_max_C = 60.0f;       // Limite máximo
    float temp_hysteresis_C = 2.0f; // Histérese para reentrada após corte
    // --- Banda de Temperatura AUTO (v1.3.0+) ---
    bool  auto_band_enabled = false;
    float auto_band_min_C   = 40.0f;
    float auto_band_max_C   = 65.0f;
    // --- Banda de Temperatura MANUAL (v1.3.0+) ---
    bool  manual_band_enabled = false;
    float manual_band_min_C   = 40.0f;
    float manual_band_max_C   = 65.0f;
};

// Estrutura de configuração PWM multi-canal (4 canais)
struct PWMConfig {
    // Configuração individual de cada canal
    PWMChannelConfig channels[4];
    
    // Configuração global de desfasamento
    bool phase_shift_enabled = true;  // Desfasamento entre canais ativo
    
    // Cascade multi-channel (v1.2.0+)
    bool cascade_enabled = false;     // Desligado por defeito (compat. retrocompatível)
    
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
        // Canal 0 ativo por default (compatibilidade)
        channels[0].enabled = true;
        strncpy(channels[0].name, "Resistencia 1", sizeof(channels[0].name) - 1);
        strncpy(channels[1].name, "Resistencia 2", sizeof(channels[1].name) - 1);
        strncpy(channels[2].name, "Resistencia 3", sizeof(channels[2].name) - 1);
        strncpy(channels[3].name, "Resistencia 4", sizeof(channels[3].name) - 1);
        // Default cascade order = índice físico (1..4)
        for (uint8_t i = 0; i < 4; i++) channels[i].order = i + 1;
    }
};

// Configuração de Sensores de Temperatura
struct SensorConfig {
    char water_id[17] = "";     // Address HEX string (16 chars + null) — Termoacumulador
    char triac_id[17] = "";     // TRIAC (proteção térmica)
    char env_id[17] = "";
    char env_name[25] = "";     // (v1.3.0) editable name for env
    char extra_id[17] = "";      // Custom sensor address
    char extra_name[25] = "";    // Custom sensor name
    char extra2_id[17] = "";     // Extra 2 sensor address
    char extra2_name[25] = "";   // Extra 2 sensor name
    char extra3_id[17] = "";     // Extra 3 sensor address
    char extra3_name[25] = "";   // Extra 3 sensor name
    char extra4_id[17] = "";     // (v1.3.0) Extra 4 sensor address
    char extra4_name[25] = "";   // (v1.3.0) Extra 4 sensor name
    char extra5_id[17] = "";     // (v1.3.0) Extra 5 sensor address
    char extra5_name[25] = "";   // (v1.3.0) Extra 5 sensor name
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
    // Solarman V5 (loggers WiFi Solarman/LSW — porta 8899, protocolo proprietário V5)
    bool use_solarman_v5 = false;   // Encapsula pedidos Modbus RTU em frames V5 do logger
    uint32_t logger_sn = 0;         // Nº de série do LOGGER Solarman (não do inversor)
    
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
    
    // GoodWe SEMS Portal Cloud (fonte goodwe_sems)
    char sems_plant_id[48] = "";    // ID da central (powerStationId) no SEMS Portal (GUID 36 chars)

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

// Tipos de tarifa elétrica
enum class TariffType : uint8_t {
    NONE = 0,       // Sem tarifário (tarifa simples)
    BI_HORARIO = 1, // Bi-horário: Vazio + Fora de Vazio
    TRI_HORARIO = 2 // Tri-horário: Super Vazio + Vazio + Ponta
};

// Período tarifário (resultado do cálculo)
enum class TariffPeriod : uint8_t {
    UNKNOWN = 0,
    VAZIO = 1,       // Cheap (off-peak)
    FORA_VAZIO = 2,  // Normal (mid-peak) - bi-horário
    PONTA = 3,       // Expensive (peak) - tri-horário
    SUPER_VAZIO = 4  // Cheapest (super off-peak) - tri-horário
};

// Configuração de tarifário
struct TariffConfig {
    TariffType type = TariffType::NONE;
    
    // Bi-horário: período de vazio (ex: 22:00-08:00)
    uint8_t vazio_start_hour = 22;
    uint8_t vazio_start_min = 0;
    uint8_t vazio_end_hour = 8;
    uint8_t vazio_end_min = 0;
    
    // Tri-horário: super vazio (ex: 02:00-06:00)
    uint8_t super_vazio_start_hour = 2;
    uint8_t super_vazio_start_min = 0;
    uint8_t super_vazio_end_hour = 6;
    uint8_t super_vazio_end_min = 0;
    
    // Tri-horário: ponta (ex: 09:00-12:00 e 18:30-21:00) - 2 períodos
    uint8_t ponta1_start_hour = 9;
    uint8_t ponta1_start_min = 0;
    uint8_t ponta1_end_hour = 12;
    uint8_t ponta1_end_min = 0;
    uint8_t ponta2_start_hour = 18;
    uint8_t ponta2_start_min = 30;
    uint8_t ponta2_end_hour = 21;
    uint8_t ponta2_end_min = 0;
    
    // Acção durante vazio/super-vazio: forçar aquecimento
    bool force_heat_vazio = false;       // Aquecer durante vazio
    uint8_t vazio_pwm = 178;             // PWM durante vazio (~70%)
    float vazio_temp_max = 65.0f;        // Temp máxima durante vazio
    
    bool force_heat_super_vazio = false; // Aquecer durante super vazio
    uint8_t super_vazio_pwm = 255;       // PWM durante super vazio (100%)
    float super_vazio_temp_max = 70.0f;  // Temp máxima durante super vazio
    
    // Acção durante ponta: limitar
    bool limit_ponta = false;            // Limitar durante ponta
    uint8_t ponta_max_pwm = 0;           // Max PWM durante ponta (0 = desligar)
};

// Estrutura de autenticação HTTP
struct AuthConfig {
    bool enabled = false;
    char username[32] = "admin";
    char password[32] = "";
};

// DuckDNS Dynamic DNS updater
struct DuckDNSConfig {
    bool enabled = false;
    char subdomain[48] = "";   // ex: "meudiverter" (sem .duckdns.org)
    char token[48] = "";       // token da conta DuckDNS
    uint16_t interval_min = 5; // intervalo de actualização (minutos)
};

// Estrutura de configuração geral do sistema
struct SystemConfig {
    char device_name[32] = "SolarDiverter";
    OperationMode mode = OperationMode::NORMAL;
    AuthConfig auth;
    DuckDNSConfig duckdns;
    
    // Time & System
    char ntp_server[64] = "pool.ntp.org";
    char timezone[64] = "WET0WEST,M3.5.0/1,M10.5.0"; // Portugal
    char language[6] = "pt";               // UI language preference (pt,en,fr,es)
    char ui_theme[8] = "dark";             // UI theme preference (dark,light)
    uint32_t display_timeout_s = 180;          // Segundos para desligar ecrã
    
    // Boost global (painel Boost / HA) — persistido para sobreviver a reboot
    uint8_t  boost_duty_pct = 80;      // Potência do Boost (%) — default para UI e HA
    uint16_t boost_duration_min = 60;  // Duração default do Boost (min) para UI e HA
    
    // Schedules (4 slots)
    ScheduleConfig schedules[4];

    WiFiConfig wifi;
    MQTTConfig mqtt;
    EnergySourceConfig source; // Nova configuração modular (PRIMÁRIO - gestão completa)

    // Dispositivos secundários PV (PRO) - até 2 leitores adicionais para PV.
    // Quando enabled, getPvPower() destes substitui/agrega o PV do primário.
    bool source_pv1_enabled = false;
    bool source_pv2_enabled = false;
    EnergySourceConfig source_pv1;
    EnergySourceConfig source_pv2;

    // Bateria AC acoplada (PRO) - bateria externa independente do inversor principal.
    // Quando enabled, sobrepõe battery_soc e battery_power_w do estado global.
    // Permite protecção de descarga e prioridade de bateria com baterias standalone.
    bool source_battery_enabled = false;
    EnergySourceConfig source_battery;

    SensorConfig sensors;      // Temerature Sensors Config
    
    // Configurações legadas (podem ser removidas gradualmente)
    ShellyEMConfig shelly_em;
    Shelly3EMConfig shelly_3em;
    ShellyPro3EMConfig shelly_pro_3em;  // Shelly Pro 3EM Gen2/Gen3 com mesmas opções do Gen1
    InversorConfig inversor;
    OnofreHANConfig onofre_han;
    PWMConfig pwm;
    
    DataSourceType data_source = DataSourceType::NONE;
    
    // Limiares de controlo
    float excess_power_threshold_w = 50.0f;   // Target grid export (0 = zero export)
    float hysteresis_w = 30.0f;               // Dead band to prevent oscillations
    float min_battery_soc = 80.0f;            // SOC mínimo da bateria (Default 80% - prioriza bateria)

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
    bool min_temp_override_all = true;        // Min-temp sobrepõe-se à proteção de bateria e agendamentos (default ON)

    // Modo de prioridade de bateria
    // Quando ativo, só desvia energia que iria para a rede, preservando o carregamento da bateria
    // Requer inversor híbrido com suporte a battery_power (Solax, FreeDS, MQTT)
    bool battery_priority_mode = true;
    float battery_discharge_threshold_w = 50.0f;  // Potência mínima de descarga para cortar PWM

    // Detecção de termostato saturado (termoacumulador cheio)
    // Quando PWM alto + rede a exportar (OU bateria cheia), ignora leituras por 2min
    bool thermostat_detect_enabled = false;      // Ativar/desativar detecção
    float thermostat_grid_export_w = 200.0f;     // Limiar de exportação para activar (W)
    float thermostat_soc_max = 98.0f;            // SOC% considerado "bateria cheia" (0 = ignorar SOC)
    float thermostat_pwm_min_pct = 50.0f;        // PWM mínimo para activar (%, 0-100)
    
    // Tarifário elétrico (bi-horário/tri-horário)
    TariffConfig tariff;

    // ── Load Meter (PRO) ──────────────────────────────────────────────────
    // Medidor externo colocado em série com o diverter/resistência.
    // Quando enabled, substitui a estimativa PWM por leitura real de potência.
    // Suporta Shelly Plug/1PM Gen1 (/status → meters[]) e
    //                 Shelly Plus/Pro (/rpc/Shelly.GetStatus → switch:0.apower).
    bool load_meter_enabled = false;
    char load_meter_ip[16]       = "";
    char load_meter_username[32] = "";
    char load_meter_password[64] = "";
};

#endif // CONFIG_H
