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
        Serial.printf("[Sigenergy] ERROR: Invalid IP address: %s\n", ip_);
        has_error_ = true;
        return;
    }

    Serial.printf("[Sigenergy] Testing TCP connection to %s:%d...\n", ip_, port_);
    
    // Primeiro testar se TCP funciona
    WiFiClient testClient;
    testClient.setTimeout(5000);
    if (testClient.connect(ip_address, port_, 500)) {
        Serial.println("[Sigenergy] TCP connection test: OK");
        testClient.stop();
    } else {
        Serial.println("[Sigenergy] ERROR: TCP connection test FAILED - check IP/port/firewall");
        has_error_ = true;
        return;
    }
    
    delay(100);
    
    Serial.printf("[Sigenergy] Initializing Modbus TCP client...\n");
    sigenergy_modbus_client.setTimeout(5000);
    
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
    if (millis() - last_poll >= 5000) { // Poll every 5 seconds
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
        delay(200);
        if (!sigenergy_modbus_client.begin(ip_address, port_)) {
            Serial.println("[Sigenergy] ERROR: Reconnection failed");
            has_error_ = true;
            return;
        }
        Serial.println("[Sigenergy] Reconnected OK");
        delay(100);
    }

    // Sigenergy pode usar diferentes endereços base dependendo do firmware
    // Vamos tentar ler registos em blocos menores para diagnostico
    
    uint16_t buffer[50];
    memset(buffer, 0, sizeof(buffer));
    
    // Tentar primeiro com HOLDING_REGISTERS (função 0x03)
    Serial.printf("[Sigenergy] Reading holding registers 30005-30048 from slave %d...\n", slave_id_);
    
    bool success = sigenergy_modbus_client.requestFrom(slave_id_, HOLDING_REGISTERS, 30005, 44);
    
    if (!success) {
        Serial.println("[Sigenergy] HOLDING_REGISTERS failed, trying INPUT_REGISTERS...");
        
        // Tentar com INPUT_REGISTERS (função 0x04)
        success = sigenergy_modbus_client.requestFrom(slave_id_, INPUT_REGISTERS, 30005, 44);
        
        if (!success) {
            Serial.printf("[Sigenergy] ERROR: Both register types failed. Error code: %d\n", 
                         sigenergy_modbus_client.lastError());
            Serial.println("[Sigenergy] Possible causes:");
            Serial.println("  - Wrong Slave ID (try 1, 247, or check inverter settings)");
            Serial.println("  - Wrong register addresses");
            Serial.println("  - Modbus TCP not enabled on inverter");
            has_error_ = true;
            return;
        }
        Serial.println("[Sigenergy] INPUT_REGISTERS worked!");
    }

    // Read all available data
    int count = 0;
    while (sigenergy_modbus_client.available() && count < 44) {
        buffer[count] = sigenergy_modbus_client.read();
        count++;
    }
    
    Serial.printf("[Sigenergy] Received %d registers\n", count);
    
    if (count < 10) {
        Serial.println("[Sigenergy] ERROR: Too few registers received");
        has_error_ = true;
        return;
    }
    
    // DEBUG: Imprimir primeiros registos raw
    Serial.print("[Sigenergy] Raw registers [0-9]: ");
    for (int i = 0; i < 10 && i < count; i++) {
        Serial.printf("%04X ", buffer[i]);
    }
    Serial.println();
    
    parseRegisters(buffer);
    has_error_ = false;
    sigenergy_last_update_ms = millis();
    
    Serial.printf("[Sigenergy] Parsed: Grid=%.1fW PV=%.1fW SOC=%.0f%% Batt=%.1fW MaxChg=%.1fW\n",
                  grid_power_, pv_power_, battery_soc_, battery_power_, max_charge_power_);
}

void SigenergyModbusTCP::parseRegisters(const uint16_t* registers) {
    // Sigenergy Register Map (base 30005, offset from base):
    // 30005 (offset 0-1): Grid Power (S32, Gain 1000)
    // 30014 (offset 9): Battery SOC (U16, Gain 10)
    // 30035 (offset 30-31): PV Power (S32, Gain 1000)
    // 30037 (offset 32-33): Battery Power (S32, Gain 1000)
    // 30047 (offset 42-43): Max Charge Power (U32, Gain 1000)

    // Grid Power (S32 Big-Endian, Gain: 1000)
    // Positive = importing, Negative = exporting
    int32_t raw_grid_power = ((int32_t)registers[0] << 16) | registers[1];
    grid_power_ = raw_grid_power / 1000.0f;

    // Battery SOC (U16, Gain: 10)
    uint16_t raw_battery_soc = registers[9];
    battery_soc_ = raw_battery_soc / 10.0f;

    // PV Power (S32 Big-Endian, Gain: 1000)
    int32_t raw_pv_power = ((int32_t)registers[30] << 16) | registers[31];
    pv_power_ = raw_pv_power / 1000.0f;

    // Battery Power (S32 Big-Endian, Gain: 1000)
    int32_t raw_battery_power = ((int32_t)registers[32] << 16) | registers[33];
    battery_power_ = raw_battery_power / 1000.0f;

    // Max Battery Charge Power (U32 Big-Endian, Gain: 1000)
    uint32_t raw_max_charge_power = ((uint32_t)registers[42] << 16) | registers[43];
    max_charge_power_ = raw_max_charge_power / 1000.0f;
    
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