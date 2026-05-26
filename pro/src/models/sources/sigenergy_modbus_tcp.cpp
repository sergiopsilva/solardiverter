#include "models/sources/sigenergy_modbus_tcp.h"
#include "models/energy_source.h"
#include <IPAddress.h>
#include <WiFiClient.h>
#include <WiFi.h>
#include <ArduinoModbus.h>

// Cliente por instância (evita conflitos com múltiplas fontes)
static WiFiClient sigenergy_wifi_client;
static ModbusTCPClient sigenergy_modbus_client(sigenergy_wifi_client);
static uint32_t sigenergy_last_update_ms = 0;
static String sigenergy_ip_copy;  // Cópia do IP para evitar dangling pointer

SigenergyModbusTCP::SigenergyModbusTCP(const char* ip, uint16_t port, uint8_t slave_id)
    : port_(port), slave_id_(slave_id) {
    sigenergy_ip_copy = String(ip);
    ip_ = sigenergy_ip_copy.c_str();
    Serial.printf("[Sigenergy] Configured: IP=%s Port=%d SlaveID=%d\n", ip_, port_, slave_id_);
}

void SigenergyModbusTCP::begin() {
    IPAddress ip_address;
    if (!ip_address.fromString(ip_)) {
        // Try DNS resolution
        Serial.printf("[Sigenergy] Resolving hostname: %s\n", ip_);
        if (WiFi.hostByName(ip_, ip_address) != 1) {
            Serial.printf("[Sigenergy] ERROR: DNS resolution failed for: %s\n", ip_);
            has_error_ = true;
            return;
        }
        Serial.printf("[Sigenergy] Resolved to: %s\n", ip_address.toString().c_str());
    }

    Serial.printf("[Sigenergy] Testing TCP connection to %s:%d...\n", ip_, port_);
    
    // Primeiro testar se TCP funciona
    WiFiClient testClient;
    testClient.setTimeout(1500);
    if (testClient.connect(ip_address, port_)) {
        Serial.println("[Sigenergy] TCP connection test: OK");
        testClient.stop();
    } else {
        Serial.println("[Sigenergy] ERROR: TCP connection test FAILED - check IP/port/firewall");
        has_error_ = true;
        return;
    }
    
    delay(100);
    
    Serial.printf("[Sigenergy] Initializing Modbus TCP client...\n");
    sigenergy_modbus_client.setTimeout(1500);
    
    if (!sigenergy_modbus_client.begin(ip_address, port_)) {
        Serial.println("[Sigenergy] ERROR: Modbus TCP client init failed");
        has_error_ = true;
    } else {
        Serial.println("[Sigenergy] Modbus TCP client initialized OK");
        has_error_ = false;
    }
}

void SigenergyModbusTCP::loop() {
    static unsigned long last_poll = 0;
    uint32_t poll_interval = (consecutive_failures_ >= 3) ? 15000 : 5000;
    if (millis() - last_poll >= poll_interval) {
        poll();
        last_poll = millis();
    }
}

void SigenergyModbusTCP::poll() {
    IPAddress ip_address;
    if (!ip_address.fromString(ip_)) {
        Serial.printf("[Sigenergy] ERROR: Invalid IP in poll: %s\n", ip_);
        has_error_ = true;
        return;
    }

    // Reconnect if needed
    if (!sigenergy_modbus_client.connected()) {
        Serial.printf("[Sigenergy] Not connected. Reconnecting to %s:%d...\n", ip_, port_);
        sigenergy_modbus_client.stop();
        delay(100);
        if (!sigenergy_modbus_client.begin(ip_address, port_)) {
            Serial.println("[Sigenergy] ERROR: Reconnection failed");
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
            return;
        }
        Serial.println("[Sigenergy] Reconnected OK");
        delay(50);
    }

    // Sigenergy Hybrid Inverter Register Map (from official manual):
    // Block 1: 30587-30604 (18 regs) - Grid power, battery power, SOC, SOH
    // Block 2: 31035-31036 (2 regs) - PV power
    
    uint16_t block1[20];  // 30587-30604
    uint16_t block2[4];   // 31035-31036
    memset(block1, 0, sizeof(block1));
    memset(block2, 0, sizeof(block2));
    
    // Read Block 1: 30587-30604 (18 registers)
    Serial.printf("[Sigenergy] Reading registers 30587-30604 from slave %d...\n", slave_id_);
    
    bool success1 = sigenergy_modbus_client.requestFrom(slave_id_, HOLDING_REGISTERS, 30587, 18);
    if (!success1) {
        success1 = sigenergy_modbus_client.requestFrom(slave_id_, INPUT_REGISTERS, 30587, 18);
    }
    
    if (!success1) {
        Serial.printf("[Sigenergy] ERROR: Block1 read failed. Error: %d\n", sigenergy_modbus_client.lastError());
        has_error_ = true;
        if (consecutive_failures_ < 255) consecutive_failures_++;
        return;
    }
    
    int count1 = 0;
    while (sigenergy_modbus_client.available() && count1 < 18) {
        block1[count1++] = sigenergy_modbus_client.read();
    }
    
    // Read Block 2: 31035-31036 (2 registers) - PV Power
    Serial.printf("[Sigenergy] Reading registers 31035-31036 from slave %d...\n", slave_id_);
    
    bool success2 = sigenergy_modbus_client.requestFrom(slave_id_, HOLDING_REGISTERS, 31035, 2);
    if (!success2) {
        success2 = sigenergy_modbus_client.requestFrom(slave_id_, INPUT_REGISTERS, 31035, 2);
    }
    
    if (!success2) {
        Serial.printf("[Sigenergy] ERROR: Block2 read failed. Error: %d\n", sigenergy_modbus_client.lastError());
        has_error_ = true;
        if (consecutive_failures_ < 255) consecutive_failures_++;
        return;
    }
    
    int count2 = 0;
    while (sigenergy_modbus_client.available() && count2 < 2) {
        block2[count2++] = sigenergy_modbus_client.read();
    }
    
    Serial.printf("[Sigenergy] Received %d + %d registers\n", count1, count2);
    
    if (count1 < 15 || count2 < 2) {
        Serial.println("[Sigenergy] ERROR: Too few registers received");
        has_error_ = true;
        if (consecutive_failures_ < 255) consecutive_failures_++;
        return;
    }
    
    // Parse registers according to official Sigenergy manual
    parseRegisters(block1, block2);
    has_error_ = false;
    consecutive_failures_ = 0;
    sigenergy_last_update_ms = millis();
    
    Serial.printf("[Sigenergy] Parsed: Grid=%.1fW PV=%.1fW SOC=%.0f%% Batt=%.1fW MaxChg=%.1fW\n",
                  grid_power_, pv_power_, battery_soc_, battery_power_, max_charge_power_);
}

void SigenergyModbusTCP::parseRegisters(const uint16_t* block1, const uint16_t* block2) {
    // Sigenergy Hybrid Inverter Register Map (Official Manual):
    // 
    // Block1 base = 30587:
    // 30587 (offset 0-1): Active Power/Grid Power (S32, Gain 1000) - kW
    // 30589 (offset 2-3): Reactive Power (S32, Gain 1000) - kVar
    // 30591 (offset 4-5): Max Battery Charge Power (U32, Gain 1000) - kW
    // 30593 (offset 6-7): Max Battery Discharge Power (U32, Gain 1000) - kW
    // 30595 (offset 8-9): Available Battery Charge Energy (U32, Gain 100) - kWh
    // 30597 (offset 10-11): Available Battery Discharge Energy (U32, Gain 100) - kWh
    // 30599 (offset 12-13): Battery Charge/Discharge Power (S32, Gain 1000) - kW
    // 30601 (offset 14): Battery SOC (U16, Gain 10) - %
    // 30602 (offset 15): Battery SOH (U16, Gain 10) - %
    // 30603 (offset 16): Average Cell Temperature (S16, Gain 10) - °C
    // 30604 (offset 17): Average Cell Voltage (U16, Gain 1000) - V
    //
    // Block2 base = 31035:
    // 31035 (offset 0-1): PV Power (S32, Gain 1000) - kW

    // Grid Power (S32 Big-Endian, Gain: 1000) - offset 0-1 from 30587
    // Positive = importing from grid, Negative = exporting to grid
    int32_t raw_grid_power = ((int32_t)block1[0] << 16) | block1[1];
    if (raw_grid_power == (int32_t)0x80000000) raw_grid_power = 0;  // SunSpec S32 NaN
    grid_power_ = raw_grid_power / 1000.0f * 1000.0f;  // kW to W

    // Max Battery Charge Power (U32 Big-Endian, Gain: 1000) - offset 4-5 from 30587
    uint32_t raw_max_charge = ((uint32_t)block1[4] << 16) | block1[5];
    if (raw_max_charge == 0xFFFFFFFF) raw_max_charge = 0;  // SunSpec U32 NaN
    max_charge_power_ = raw_max_charge / 1000.0f * 1000.0f;  // kW to W

    // Battery Power (S32 Big-Endian, Gain: 1000) - offset 12-13 from 30587
    // Positive = charging, Negative = discharging
    int32_t raw_battery_power = ((int32_t)block1[12] << 16) | block1[13];
    if (raw_battery_power == (int32_t)0x80000000) raw_battery_power = 0;  // SunSpec S32 NaN
    battery_power_ = raw_battery_power / 1000.0f * 1000.0f;  // kW to W

    // Battery SOC (U16, Gain: 10) - offset 14 from 30587
    uint16_t raw_battery_soc = block1[14];
    if (raw_battery_soc == 0xFFFF) raw_battery_soc = 0;  // SunSpec U16 NaN
    battery_soc_ = raw_battery_soc / 10.0f;

    // PV Power (S32 Big-Endian, Gain: 1000) - offset 0-1 from 31035
    int32_t raw_pv_power = ((int32_t)block2[0] << 16) | block2[1];
    if (raw_pv_power == (int32_t)0x80000000) raw_pv_power = 0;  // SunSpec S32 NaN
    pv_power_ = raw_pv_power / 1000.0f * 1000.0f;  // kW to W
    
    // Sanity checks
    if (battery_soc_ > 100.0f) battery_soc_ = 100.0f;
    if (battery_soc_ < 0.0f) battery_soc_ = 0.0f;
}

uint32_t SigenergyModbusTCP::getLastUpdateMs() const {
    return sigenergy_last_update_ms;
}

EnergySourceCapabilities SigenergyModbusTCP::capabilities() const {
    return {
        .has_export_power = true,
        .has_pv_power = true,
        .has_soc = true,
        .has_ess_power = true,
        .has_max_charge_power = true
    };
}