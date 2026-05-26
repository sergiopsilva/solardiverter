/**
 * @file modbus_scanner.cpp
 * @brief Implementação do Modbus Scanner para SolarDiverter Pro
 */

#include "models/sources/modbus_scanner.h"
#include <ArduinoJson.h>

// ============================================================================
// Constructor / Destructor
// ============================================================================

ModbusScanner::ModbusScanner()
    : modbus_client_(wifi_client_),
      state_(ScanState::IDLE),
      cancelled_(false),
      connected_(false) {
    memset(&progress_, 0, sizeof(progress_));
    strcpy(progress_.status_message, "Idle");
}

ModbusScanner::~ModbusScanner() {
    disconnect();
}

void ModbusScanner::setConfig(const ModbusScanConfig& config) {
    config_ = config;
}

// ============================================================================
// Async Scan (FreeRTOS Task)
// ============================================================================

static void scanTaskFunc(void* param) {
    ModbusScanner* scanner = static_cast<ModbusScanner*>(param);
    
    if (scanner->getLastScanType() == AsyncScanType::SLAVES) {
        Serial.println("[Scanner] Async slave scan started");
        scanner->scanSlaveIds();
        Serial.println("[Scanner] Async slave scan finished");
    } else if (scanner->getLastScanType() == AsyncScanType::REGISTERS) {
        Serial.println("[Scanner] Async register scan started");
        auto& params = scanner->getAsyncRegParams();
        scanner->scanRegisters(params.slave_id, params.reg_type, params.start_addr, params.end_addr);
        Serial.println("[Scanner] Async register scan finished");
    }
    
    scanner->clearTaskHandle();
    vTaskDelete(NULL);
}

bool ModbusScanner::startAsyncSlaveScan() {
    if (isScanning() || scan_task_handle_ != nullptr) {
        Serial.println("[Scanner] Scan already in progress");
        return false;
    }
    
    last_scan_type_ = AsyncScanType::SLAVES;
    
    BaseType_t ret = xTaskCreatePinnedToCore(
        scanTaskFunc,
        "modbus_scan",
        12288,  // 12KB stack for Modbus operations
        this,
        1,
        &scan_task_handle_,
        0  // core 0 (protocol core)
    );
    
    if (ret != pdPASS) {
        Serial.println("[Scanner] Failed to create scan task");
        scan_task_handle_ = nullptr;
        return false;
    }
    
    return true;
}

bool ModbusScanner::startAsyncRegisterScan(uint8_t slave_id, ScanRegType reg_type, uint16_t start_addr, uint16_t end_addr) {
    if (isScanning() || scan_task_handle_ != nullptr) {
        Serial.println("[Scanner] Scan already in progress");
        return false;
    }
    
    last_scan_type_ = AsyncScanType::REGISTERS;
    async_reg_params_.slave_id = slave_id;
    async_reg_params_.reg_type = reg_type;
    async_reg_params_.start_addr = start_addr;
    async_reg_params_.end_addr = end_addr;
    
    BaseType_t ret = xTaskCreatePinnedToCore(
        scanTaskFunc,
        "modbus_scan",
        12288,  // 12KB stack for Modbus operations
        this,
        1,
        &scan_task_handle_,
        0  // core 0 (protocol core)
    );
    
    if (ret != pdPASS) {
        Serial.println("[Scanner] Failed to create scan task");
        scan_task_handle_ = nullptr;
        return false;
    }
    
    return true;
}

// ============================================================================
// Connection Management
// ============================================================================

bool ModbusScanner::connect() {
    if (connected_) {
        Serial.println("[Scanner] Already connected");
        return true;
    }
    
    IPAddress ip;
    if (!ip.fromString(config_.ip)) {
        // Try DNS resolution
        Serial.printf("[Scanner] Resolving hostname: %s\n", config_.ip);
        if (WiFi.hostByName(config_.ip, ip) != 1) {
            Serial.printf("[Scanner] DNS resolution failed for: %s\n", config_.ip);
            return false;
        }
        Serial.printf("[Scanner] Resolved to: %s\n", ip.toString().c_str());
    }
    
    Serial.printf("[Scanner] Connecting to %s:%d (timeout=%dms)...\n", config_.ip, config_.port, config_.timeout_ms);
    
    modbus_client_.setTimeout(config_.timeout_ms);
    
    if (!modbus_client_.begin(ip, config_.port)) {
        Serial.printf("[Scanner] Connection FAILED to %s:%d\n", config_.ip, config_.port);
        return false;
    }
    
    connected_ = true;
    Serial.printf("[Scanner] Connected OK to %s:%d\n", config_.ip, config_.port);
    return true;
}

void ModbusScanner::disconnect() {
    if (connected_) {
        modbus_client_.stop();
        connected_ = false;
    }
}

// ============================================================================
// Slave ID Scanning
// ============================================================================

std::vector<SlaveIdResult> ModbusScanner::scanSlaveIds() {
    slave_results_.clear();
    state_ = ScanState::SCANNING_SLAVES;
    cancelled_ = false;
    
    uint16_t total = config_.slave_id_end - config_.slave_id_start + 1;
    uint16_t current = 0;
    
    updateProgress(ScanState::SCANNING_SLAVES, 0, total, "Scanning slave IDs...");
    
    for (uint8_t id = config_.slave_id_start; id <= config_.slave_id_end && !cancelled_; id++) {
        SlaveIdResult result = testSlaveId(id);
        if (result.responds) {
            slave_results_.push_back(result);
        }
        
        current++;
        updateProgress(ScanState::SCANNING_SLAVES, current, total, "Scanning slave IDs...");
        
        delay(config_.delay_between_reads_ms);
    }
    
    state_ = cancelled_ ? ScanState::CANCELLED : ScanState::COMPLETED;
    updateProgress(state_, total, total, cancelled_ ? "Cancelled" : "Slave scan complete");
    
    return slave_results_;
}

SlaveIdResult ModbusScanner::testSlaveId(uint8_t slave_id) {
    SlaveIdResult result;
    result.slave_id = slave_id;
    result.responds = false;
    result.response_time_ms = 0;
    result.error_code = 0;
    
    // Disconnect and reconnect for each slave ID test (more reliable)
    disconnect();
    
    if (!connect()) {
        result.error_code = 255; // Connection error
        Serial.printf("[Scanner] Connection failed for slave %d\n", slave_id);
        return result;
    }
    
    uint32_t start = millis();
    
    // Common register addresses to test (different devices respond at different addresses)
    // Includes SMA range (30xxx), SunSpec/SolarEdge (40xxx), and standard Modbus (0-3000)
    static const uint16_t test_registers[] = {0, 1, 100, 1000, 3000, 30000, 30775, 30865, 40000, 40069};
    static const size_t num_test_regs = sizeof(test_registers) / sizeof(test_registers[0]);
    
    // Try Holding Registers (FC 0x03) at multiple addresses
    for (size_t i = 0; i < num_test_regs && !result.responds; i++) {
        long val = modbus_client_.holdingRegisterRead(slave_id, test_registers[i]);
        if (val >= 0) {
            result.responds = true;
            Serial.printf("[Scanner] Slave %d responds at HR %d = %ld\n", slave_id, test_registers[i], val);
            break;
        }
        delay(50); // Small delay between attempts
    }
    
    // Try Input Registers (FC 0x04) at multiple addresses if holding failed
    if (!result.responds) {
        for (size_t i = 0; i < num_test_regs && !result.responds; i++) {
            long val = modbus_client_.inputRegisterRead(slave_id, test_registers[i]);
            if (val >= 0) {
                result.responds = true;
                Serial.printf("[Scanner] Slave %d responds at IR %d = %ld\n", slave_id, test_registers[i], val);
                break;
            }
            delay(50); // Small delay between attempts
        }
    }
    
    result.response_time_ms = millis() - start;
    
    if (!result.responds) {
        Serial.printf("[Scanner] Slave %d no response\n", slave_id);
    }
    
    return result;
}

// ============================================================================
// Register Scanning
// ============================================================================

std::vector<ModbusScanResult> ModbusScanner::scanRegisters(
    uint8_t slave_id,
    ScanRegType reg_type,
    uint16_t start_addr,
    uint16_t end_addr
) {
    register_results_.clear();
    state_ = ScanState::SCANNING_REGISTERS;
    cancelled_ = false;
    
    Serial.printf("[Scanner] scanRegisters: slave=%d type=%s range=%d-%d\n", 
                  slave_id, reg_type == ScanRegType::HOLDING ? "HOLDING" : "INPUT", start_addr, end_addr);
    
    // Force fresh connection for each scan (async tasks may have stale connections)
    disconnect();
    
    if (!connect()) {
        state_ = ScanState::ERROR;
        updateProgress(ScanState::ERROR, 0, 0, "Connection failed");
        Serial.println("[Scanner] Connection failed in scanRegisters");
        return register_results_;
    }
    
    uint16_t total = end_addr - start_addr + 1;
    uint16_t current = 0;
    uint16_t valid_count = 0;
    
    updateProgress(ScanState::SCANNING_REGISTERS, 0, total, "Scanning registers...");
    
    for (uint16_t addr = start_addr; addr <= end_addr && !cancelled_; addr++) {
        ModbusScanResult result;
        result.address = addr;
        result.reg_type = reg_type;
        result.valid = false;
        
        uint32_t start = millis();
        
        // Read 1 register (16-bit)
        long val16;
        if (reg_type == ScanRegType::HOLDING) {
            val16 = modbus_client_.holdingRegisterRead(slave_id, addr);
        } else {
            val16 = modbus_client_.inputRegisterRead(slave_id, addr);
        }
        
        result.response_time_ms = millis() - start;
        
        if (val16 >= 0) {
            result.valid = true;
            result.raw16 = (uint16_t)val16;
            result.as_uint16 = result.raw16;
            result.as_int16 = (int16_t)result.raw16;
            valid_count++;
            
            Serial.printf("[Scanner] Reg %d = %ld (0x%04X)\n", addr, val16, (uint16_t)val16);
            
            // Try 32-bit read if enabled
            if (config_.detect_32bit && addr < end_addr) {
                uint16_t buffer[2];
                bool success32 = readRegisters(slave_id, reg_type, addr, 2, buffer);
                
                if (success32) {
                    result.has_32bit = true;
                    result.raw32 = toUint32_ABCD(buffer[0], buffer[1]);
                    result.as_uint32_abcd = result.raw32;
                    result.as_uint32_dcba = toUint32_DCBA(buffer[0], buffer[1]);
                    result.as_int32_abcd = (int32_t)result.as_uint32_abcd;
                    result.as_int32_dcba = (int32_t)result.as_uint32_dcba;
                    result.as_float32_abcd = toFloat32(result.as_uint32_abcd);
                    result.as_float32_dcba = toFloat32(result.as_uint32_dcba);
                    result.as_float32_badc = toFloat32(toUint32_BADC(buffer[0], buffer[1]));
                    result.as_float32_cdab = toFloat32(toUint32_CDAB(buffer[0], buffer[1]));
                }
            }
            
            // Interpret values and suggest type/role
            interpretValues(result);
            
            // Temporal analysis if enabled
            if (config_.temporal_analysis) {
                analyzeTemporalVariation(result, slave_id);
            }
            
            register_results_.push_back(result);
        }
        
        current++;
        updateProgress(ScanState::SCANNING_REGISTERS, current, total, "Scanning registers...");
        
        delay(config_.delay_between_reads_ms);
    }
    
    state_ = cancelled_ ? ScanState::CANCELLED : ScanState::COMPLETED;
    updateProgress(state_, total, total, cancelled_ ? "Cancelled" : "Register scan complete");
    
    Serial.printf("[Scanner] Scan complete: %d valid registers found out of %d scanned\n", 
                  register_results_.size(), total);
    
    return register_results_;
}

std::vector<ModbusScanResult> ModbusScanner::fullScan(uint8_t slave_id) {
    register_results_.clear();
    
    uint8_t target_slave = slave_id;
    
    // If no slave specified, find first responding slave
    if (target_slave == 0) {
        auto slaves = scanSlaveIds();
        if (slaves.empty()) {
            state_ = ScanState::ERROR;
            updateProgress(ScanState::ERROR, 0, 0, "No slave found");
            return register_results_;
        }
        target_slave = slaves[0].slave_id;
    }
    
    // Scan holding registers
    if (config_.scan_holding) {
        auto holding = scanRegisters(target_slave, ScanRegType::HOLDING, 
                                     config_.register_start, config_.register_end);
        register_results_.insert(register_results_.end(), holding.begin(), holding.end());
    }
    
    // Scan input registers
    if (config_.scan_input) {
        auto input = scanRegisters(target_slave, ScanRegType::INPUT_REG,
                                   config_.register_start, config_.register_end);
        register_results_.insert(register_results_.end(), input.begin(), input.end());
    }
    
    return register_results_;
}

// ============================================================================
// Register Reading Helpers
// ============================================================================

bool ModbusScanner::readRegisters(uint8_t slave_id, ScanRegType type, uint16_t addr, uint16_t count, uint16_t* buffer) {
    if (!connected_) return false;
    
    bool success;
    if (type == ScanRegType::HOLDING) {
        success = modbus_client_.requestFrom(slave_id, HOLDING_REGISTERS, addr, count);
    } else {
        success = modbus_client_.requestFrom(slave_id, INPUT_REGISTERS, addr, count);
    }
    
    if (success) {
        for (uint16_t i = 0; i < count && modbus_client_.available(); i++) {
            buffer[i] = modbus_client_.read();
        }
    }
    
    return success;
}

// ============================================================================
// Value Interpretation & Heuristics
// ============================================================================

void ModbusScanner::interpretValues(ModbusScanResult& result) {
    result.detected_type = detectDataType(result);
    result.suggested_role = suggestRole(result);
}

DetectedDataType ModbusScanner::detectDataType(const ModbusScanResult& result) {
    // 0xFFFF = SMA NaN / "not available" — não é um valor válido
    if (result.raw16 == 0xFFFF) {
        return DetectedDataType::UNKNOWN;
    }

    // Só usar float32/int32 se a leitura 32-bit foi realmente efectuada
    if (result.has_32bit) {
        if (isValidFloat(result.as_float32_abcd) && isReasonableValue(result.as_float32_abcd, DetectedDataType::FLOAT32_ABCD)) {
            return DetectedDataType::FLOAT32_ABCD;
        }
        if (isValidFloat(result.as_float32_dcba) && isReasonableValue(result.as_float32_dcba, DetectedDataType::FLOAT32_DCBA)) {
            return DetectedDataType::FLOAT32_DCBA;
        }
        // Check int32/uint32
        if (result.as_int32_abcd != 0) {
            if (abs(result.as_int32_abcd) < 1000000) {
                return DetectedDataType::INT32_ABCD;
            }
        }
    }

    // Check int16/uint16
    if (result.as_uint16 > 0 && result.as_uint16 < 65535) {
        // Could be SOC (0-100), voltage (200-260 AC or 40-60 battery), etc.
        if (result.as_uint16 <= 100) {
            return DetectedDataType::UINT16;
        }
        if (result.as_int16 >= -32000 && result.as_int16 <= 32000) {
            return DetectedDataType::INT16;
        }
        return DetectedDataType::UINT16;
    }

    return DetectedDataType::UNKNOWN;
}

SuggestedRole ModbusScanner::suggestRole(const ModbusScanResult& result) {
    float value = 0;
    
    // Get the most likely value based on detected type
    switch (result.detected_type) {
        case DetectedDataType::UINT16:
            value = result.as_uint16;
            break;
        case DetectedDataType::INT16:
            value = result.as_int16;
            break;
        case DetectedDataType::INT32_ABCD:
        case DetectedDataType::INT32_DCBA:
            value = result.as_int32_abcd;
            break;
        case DetectedDataType::FLOAT32_ABCD:
        case DetectedDataType::FLOAT32_DCBA:
            value = result.as_float32_abcd;
            break;
        default:
            value = result.as_uint16;
    }
    
    // Heuristic classification
    if (value >= 0 && value <= 100) {
        return SuggestedRole::BATTERY_SOC;
    }
    if (value >= 200 && value <= 260) {
        return SuggestedRole::AC_VOLTAGE;
    }
    if (value >= 40 && value <= 60) {
        return SuggestedRole::BATTERY_VOLTAGE;
    }
    if (value >= 48 && value <= 52) {
        return SuggestedRole::FREQUENCY;
    }
    if (abs(value) >= 100 && abs(value) <= 30000) {
        // Could be power (grid, PV, or battery)
        return SuggestedRole::GRID_POWER;
    }
    if (value >= 0 && value <= 50) {
        return SuggestedRole::AC_CURRENT;
    }
    if (value > 100000) {
        return SuggestedRole::ENERGY_TOTAL;
    }
    
    return SuggestedRole::UNKNOWN;
}

bool ModbusScanner::isValidFloat(float val) {
    return !isnan(val) && !isinf(val);
}

bool ModbusScanner::isReasonableValue(float val, DetectedDataType type) {
    // Reasonable limits for energy system values
    if (abs(val) > 1000000) return false;
    if (val < -100000 || val > 100000) return false;
    return true;
}

// ============================================================================
// Temporal Analysis
// ============================================================================

void ModbusScanner::analyzeTemporalVariation(ModbusScanResult& result, uint8_t slave_id) {
    float values[3] = {0};
    values[0] = result.as_uint16; // First reading already done
    
    for (int i = 1; i < config_.temporal_reads && i < 3; i++) {
        delay(config_.temporal_interval_ms);
        
        long val;
        if (result.reg_type == ScanRegType::HOLDING) {
            val = modbus_client_.holdingRegisterRead(slave_id, result.address);
        } else {
            val = modbus_client_.inputRegisterRead(slave_id, result.address);
        }
        
        if (val >= 0) {
            values[i] = (uint16_t)val;
        }
    }
    
    // Copy to result
    memcpy(result.temporal_values, values, sizeof(values));
    
    // Calculate variance
    float mean = (values[0] + values[1] + values[2]) / 3.0f;
    float variance = 0;
    for (int i = 0; i < 3; i++) {
        variance += pow(values[i] - mean, 2);
    }
    result.temporal_variance = variance / 3.0f;
    
    // Mark as dynamic if variance > threshold
    result.is_dynamic = (result.temporal_variance > 1.0f);
}

// ============================================================================
// Endian Conversion
// ============================================================================

uint32_t ModbusScanner::toUint32_ABCD(uint16_t hi, uint16_t lo) {
    return ((uint32_t)hi << 16) | lo;
}

uint32_t ModbusScanner::toUint32_DCBA(uint16_t hi, uint16_t lo) {
    return ((uint32_t)lo << 16) | hi;
}

uint32_t ModbusScanner::toUint32_BADC(uint16_t hi, uint16_t lo) {
    return ((uint32_t)((hi >> 8) | (hi << 8)) << 16) | ((lo >> 8) | (lo << 8));
}

uint32_t ModbusScanner::toUint32_CDAB(uint16_t hi, uint16_t lo) {
    uint16_t swapped_hi = (lo >> 8) | (lo << 8);
    uint16_t swapped_lo = (hi >> 8) | (hi << 8);
    return ((uint32_t)swapped_hi << 16) | swapped_lo;
}

float ModbusScanner::toFloat32(uint32_t raw) {
    union {
        uint32_t u;
        float f;
    } conv;
    conv.u = raw;
    return conv.f;
}

// ============================================================================
// Progress Management
// ============================================================================

void ModbusScanner::updateProgress(ScanState state, uint16_t current, uint16_t total, const char* msg) {
    progress_.state = state;
    progress_.current = current;
    progress_.total = total;
    progress_.percent = (total > 0) ? (current * 100 / total) : 0;
    strlcpy(progress_.status_message, msg, sizeof(progress_.status_message));
    
    if (progress_callback_) {
        progress_callback_(progress_);
    }
}

// ============================================================================
// String Converters
// ============================================================================

const char* ModbusScanner::dataTypeToString(DetectedDataType type) {
    switch (type) {
        case DetectedDataType::UINT16: return "uint16";
        case DetectedDataType::INT16: return "int16";
        case DetectedDataType::UINT32_ABCD: return "uint32_abcd";
        case DetectedDataType::UINT32_DCBA: return "uint32_dcba";
        case DetectedDataType::INT32_ABCD: return "int32_abcd";
        case DetectedDataType::INT32_DCBA: return "int32_dcba";
        case DetectedDataType::FLOAT32_ABCD: return "float32_abcd";
        case DetectedDataType::FLOAT32_DCBA: return "float32_dcba";
        case DetectedDataType::FLOAT32_BADC: return "float32_badc";
        case DetectedDataType::FLOAT32_CDAB: return "float32_cdab";
        default: return "unknown";
    }
}

const char* ModbusScanner::roleToString(SuggestedRole role) {
    switch (role) {
        case SuggestedRole::GRID_POWER: return "grid_power";
        case SuggestedRole::PV_POWER: return "pv_power";
        case SuggestedRole::BATTERY_POWER: return "battery_power";
        case SuggestedRole::BATTERY_SOC: return "battery_soc";
        case SuggestedRole::BATTERY_VOLTAGE: return "battery_voltage";
        case SuggestedRole::AC_VOLTAGE: return "ac_voltage";
        case SuggestedRole::AC_CURRENT: return "ac_current";
        case SuggestedRole::FREQUENCY: return "frequency";
        case SuggestedRole::ENERGY_TOTAL: return "energy_total";
        case SuggestedRole::ENERGY_TODAY: return "energy_today";
        case SuggestedRole::TEMPERATURE: return "temperature";
        case SuggestedRole::STATUS: return "status";
        default: return "unknown";
    }
}

// ============================================================================
// JSON Serialization
// ============================================================================

String ModbusScanner::slaveResultsToJson() const {
    DynamicJsonDocument doc(2048);
    JsonArray arr = doc.to<JsonArray>();
    
    for (const auto& r : slave_results_) {
        JsonObject obj = arr.createNestedObject();
        obj["slave_id"] = r.slave_id;
        obj["responds"] = r.responds;
        obj["response_time_ms"] = r.response_time_ms;
        obj["error_code"] = r.error_code;
    }
    
    String output;
    serializeJson(doc, output);
    return output;
}

String ModbusScanner::registerResultsToJson() const {
    DynamicJsonDocument doc(16384);
    JsonArray arr = doc.createNestedArray("registers");
    
    for (const auto& r : register_results_) {
        JsonObject obj = arr.createNestedObject();
        obj["address"] = r.address;
        obj["reg_type"] = (r.reg_type == ScanRegType::HOLDING) ? "H" : "I";
        obj["valid"] = r.valid;
        obj["raw_value"] = r.raw16;
        obj["raw32"] = r.raw32;
        obj["as_int16"] = r.as_int16;
        obj["as_uint16"] = r.as_uint16;
        obj["as_int32"] = r.as_int32_abcd;
        obj["as_float32"] = r.as_float32_abcd;
        obj["interpreted_value"] = r.as_float32_abcd != 0 ? r.as_float32_abcd : (float)r.as_int16;
        obj["detected_type"] = dataTypeToString(r.detected_type);
        obj["suggested_role"] = roleToString(r.suggested_role);
        obj["is_dynamic"] = r.is_dynamic;
        obj["response_time_ms"] = r.response_time_ms;
    }
    
    String output;
    serializeJson(doc, output);
    return output;
}

String ModbusScanner::progressToJson() const {
    DynamicJsonDocument doc(256);
    
    doc["state"] = static_cast<int>(progress_.state);
    doc["current"] = progress_.current;
    doc["total"] = progress_.total;
    doc["percent"] = progress_.percent;
    doc["message"] = progress_.status_message;
    
    String output;
    serializeJson(doc, output);
    return output;
}
