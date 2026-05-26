/**
 * @file modbus_scanner.h
 * @brief Modbus TCP Scanner - Auto-discovery de dispositivos e registos
 * @version 1.0
 * 
 * Funcionalidade PRO: Permite detetar automaticamente dispositivos
 * Modbus TCP e descobrir quais registos existem e retornam valores válidos.
 * 
 * Funcionalidades:
 * - Scan de Slave IDs ativos
 * - Scan de registos (Holding e Input)
 * - Heurísticas de deteção de tipo de dado
 * - Análise temporal (valores dinâmicos vs estáticos)
 * - Sugestão automática de papel (grid_power, pv_power, etc.)
 */

#ifndef MODBUS_SCANNER_H
#define MODBUS_SCANNER_H

#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoModbus.h>
#include <vector>
#include <functional>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// ============================================================================
// Configuração de Scan
// ============================================================================

struct ModbusScanConfig {
    char ip[16] = "192.168.1.1";
    uint16_t port = 502;
    uint16_t timeout_ms = 1000;
    uint8_t retries = 2;
    uint8_t delay_between_reads_ms = 50;
    
    // Limites de scan
    uint8_t slave_id_start = 1;
    uint8_t slave_id_end = 247;
    uint16_t register_start = 0;
    uint16_t register_end = 100;
    
    // Opções
    bool scan_holding = true;
    bool scan_input = true;
    bool detect_32bit = true;
    bool temporal_analysis = true;
    uint8_t temporal_reads = 3;
    uint16_t temporal_interval_ms = 500;
};

// ============================================================================
// Resultados do Scan
// ============================================================================

// Tipo de registo Modbus
enum class ScanRegType : uint8_t {
    HOLDING = 0,
    INPUT_REG = 1  // Renamed to avoid Arduino INPUT macro conflict
};

// Tipo de dado provável detetado
enum class DetectedDataType : uint8_t {
    UNKNOWN = 0,
    UINT16,
    INT16,
    UINT32_ABCD,
    UINT32_DCBA,
    INT32_ABCD,
    INT32_DCBA,
    FLOAT32_ABCD,
    FLOAT32_DCBA,
    FLOAT32_BADC,
    FLOAT32_CDAB
};

// Papel sugerido para o registo
enum class SuggestedRole : uint8_t {
    UNKNOWN = 0,
    GRID_POWER,
    PV_POWER,
    BATTERY_POWER,
    BATTERY_SOC,
    BATTERY_VOLTAGE,
    AC_VOLTAGE,
    AC_CURRENT,
    FREQUENCY,
    ENERGY_TOTAL,
    ENERGY_TODAY,
    TEMPERATURE,
    STATUS
};

// Resultado de scan de um slave ID
struct SlaveIdResult {
    uint8_t slave_id;
    bool responds;
    uint16_t response_time_ms;
    uint8_t error_code;
};

// Resultado de scan de um registo individual
struct ModbusScanResult {
    uint16_t address;
    ScanRegType reg_type;
    bool valid;
    
    // Valores brutos
    uint16_t raw16;
    uint32_t raw32;
    
    // Interpretações
    int16_t as_int16;
    uint16_t as_uint16;
    int32_t as_int32_abcd;
    int32_t as_int32_dcba;
    uint32_t as_uint32_abcd;
    uint32_t as_uint32_dcba;
    float as_float32_abcd;
    float as_float32_dcba;
    float as_float32_badc;
    float as_float32_cdab;
    
    // Análise
    DetectedDataType detected_type;
    SuggestedRole suggested_role;
    bool has_32bit;   // Leitura 32-bit foi bem-sucedida
    bool is_dynamic;  // Valor varia com tempo
    uint16_t response_time_ms;
    uint8_t error_code;
    
    // Valores temporais (se análise temporal ativa)
    float temporal_values[3];
    float temporal_variance;
    
    ModbusScanResult() : address(0), reg_type(ScanRegType::HOLDING), valid(false),
        raw16(0), raw32(0), as_int16(0), as_uint16(0),
        as_int32_abcd(0), as_int32_dcba(0), as_uint32_abcd(0), as_uint32_dcba(0),
        as_float32_abcd(0), as_float32_dcba(0), as_float32_badc(0), as_float32_cdab(0),
        detected_type(DetectedDataType::UNKNOWN), suggested_role(SuggestedRole::UNKNOWN),
        has_32bit(false), is_dynamic(false), response_time_ms(0), error_code(0), temporal_variance(0) {
            temporal_values[0] = temporal_values[1] = temporal_values[2] = 0;
        }
};

// Estado do scan em progresso
enum class ScanState : uint8_t {
    IDLE = 0,
    SCANNING_SLAVES,
    SCANNING_REGISTERS,
    ANALYZING,
    COMPLETED,
    CANCELLED,
    ERROR
};

// Progresso do scan
struct ScanProgress {
    ScanState state;
    uint16_t current;
    uint16_t total;
    uint8_t percent;
    char status_message[64];
};

// Tipo de scan async
enum class AsyncScanType : uint8_t {
    NONE = 0,
    SLAVES,
    REGISTERS
};

// Parâmetros para scan async de registos
struct AsyncRegScanParams {
    uint8_t slave_id = 1;
    ScanRegType reg_type = ScanRegType::HOLDING;
    uint16_t start_addr = 0;
    uint16_t end_addr = 100;
};

// ============================================================================
// Classe ModbusScanner
// ============================================================================

class ModbusScanner {
public:
    ModbusScanner();
    ~ModbusScanner();
    
    // Configuração
    void setConfig(const ModbusScanConfig& config);
    ModbusScanConfig& getConfig() { return config_; }
    
    // Callbacks de progresso
    using ProgressCallback = std::function<void(const ScanProgress&)>;
    void setProgressCallback(ProgressCallback cb) { progress_callback_ = cb; }
    
    // ================== Funções de Scan ==================
    
    /**
     * @brief Scan de Slave IDs ativos
     * Percorre o range de slave IDs e identifica quais respondem
     * @return Vector com resultados de cada slave ID testado
     */
    std::vector<SlaveIdResult> scanSlaveIds();
    
    /**
     * @brief Scan de um único slave ID
     * @param slave_id ID do slave a testar
     * @return Resultado do teste
     */
    SlaveIdResult testSlaveId(uint8_t slave_id);
    
    /**
     * @brief Scan de registos de um slave
     * @param slave_id ID do slave
     * @param reg_type Tipo de registo (Holding/Input)
     * @param start_addr Endereço inicial
     * @param end_addr Endereço final
     * @return Vector com resultados de cada registo
     */
    std::vector<ModbusScanResult> scanRegisters(
        uint8_t slave_id,
        ScanRegType reg_type,
        uint16_t start_addr,
        uint16_t end_addr
    );
    
    /**
     * @brief Scan completo (slaves + registos)
     * Faz scan de todos os slaves ativos e depois scan de registos
     * @param active_slaves Lista de slave IDs a scanear (vazio = auto-detect)
     * @return Mapa de slave_id -> vector de resultados
     */
    std::vector<ModbusScanResult> fullScan(uint8_t slave_id = 0);
    
    // ================== Controlo ==================
    
    /**
     * @brief Cancelar scan em progresso
     */
    void cancel() { cancelled_ = true; }
    
    /**
     * @brief Iniciar scan de slaves assíncrono (FreeRTOS task)
     * @return true se a task foi criada com sucesso
     */
    bool startAsyncSlaveScan();
    
    /**
     * @brief Iniciar scan de registos assíncrono (FreeRTOS task)
     * @return true se a task foi criada com sucesso
     */
    bool startAsyncRegisterScan(uint8_t slave_id, ScanRegType reg_type, uint16_t start_addr, uint16_t end_addr);
    
    /**
     * @brief Obter tipo de último scan (para saber que resultados devolver)
     */
    AsyncScanType getLastScanType() const { return last_scan_type_; }
    
    AsyncRegScanParams& getAsyncRegParams() { return async_reg_params_; }
    
    void clearTaskHandle() { scan_task_handle_ = nullptr; }
    
    /**
     * @brief Verificar se scan está em progresso
     */
    bool isScanning() const { return state_ != ScanState::IDLE && state_ != ScanState::COMPLETED && state_ != ScanState::CANCELLED && state_ != ScanState::ERROR; }
    
    /**
     * @brief Obter estado atual
     */
    ScanState getState() const { return state_; }
    
    /**
     * @brief Obter progresso atual
     */
    ScanProgress getProgress() const { return progress_; }
    
    // ================== Resultados ==================
    
    /**
     * @brief Obter resultados do último scan de slaves
     */
    const std::vector<SlaveIdResult>& getSlaveResults() const { return slave_results_; }
    
    /**
     * @brief Obter resultados do último scan de registos
     */
    const std::vector<ModbusScanResult>& getRegisterResults() const { return register_results_; }
    
    // ================== Utilitários ==================
    
    /**
     * @brief Converter DetectedDataType para string
     */
    static const char* dataTypeToString(DetectedDataType type);
    
    /**
     * @brief Converter SuggestedRole para string
     */
    static const char* roleToString(SuggestedRole role);
    
    /**
     * @brief Converter resultados para JSON
     */
    String slaveResultsToJson() const;
    String registerResultsToJson() const;
    String progressToJson() const;
    
private:
    ModbusScanConfig config_;
    WiFiClient wifi_client_;
    ModbusTCPClient modbus_client_;
    
    ScanState state_;
    ScanProgress progress_;
    bool cancelled_;
    bool connected_;
    
    AsyncScanType last_scan_type_ = AsyncScanType::NONE;
    AsyncRegScanParams async_reg_params_;
    TaskHandle_t scan_task_handle_ = nullptr;
    
    std::vector<SlaveIdResult> slave_results_;
    std::vector<ModbusScanResult> register_results_;
    
    ProgressCallback progress_callback_;
    
    // ================== Funções Internas ==================
    
    bool connect();
    void disconnect();
    
    // Leitura de registos
    bool readRegisters(uint8_t slave_id, ScanRegType type, uint16_t addr, uint16_t count, uint16_t* buffer);
    
    // Interpretação de dados
    void interpretValues(ModbusScanResult& result);
    
    // Conversões de endianness
    uint32_t toUint32_ABCD(uint16_t hi, uint16_t lo);
    uint32_t toUint32_DCBA(uint16_t hi, uint16_t lo);
    uint32_t toUint32_BADC(uint16_t hi, uint16_t lo);
    uint32_t toUint32_CDAB(uint16_t hi, uint16_t lo);
    float toFloat32(uint32_t raw);
    
    // Heurísticas
    DetectedDataType detectDataType(const ModbusScanResult& result);
    SuggestedRole suggestRole(const ModbusScanResult& result);
    bool isValidFloat(float val);
    bool isReasonableValue(float val, DetectedDataType type);
    
    // Análise temporal
    void analyzeTemporalVariation(ModbusScanResult& result, uint8_t slave_id);
    
    // Atualização de progresso
    void updateProgress(ScanState state, uint16_t current, uint16_t total, const char* msg);
};

#endif // MODBUS_SCANNER_H
