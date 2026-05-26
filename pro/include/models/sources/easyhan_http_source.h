#ifndef EASYHAN_HTTP_SOURCE_H
#define EASYHAN_HTTP_SOURCE_H

#include "models/energy_source.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <ArduinoJson.h>

/**
 * @brief Integration for EasyHAN - Portuguese Smart Meter Reader
 * 
 * EasyHAN is a Tasmota-based device that reads Portuguese smart meters
 * (contadores inteligentes EDP) via the HAN port using Modbus.
 * 
 * HTTP Endpoint: http://IP/cm?cmnd=Status%208 (Tasmota sensor status)
 * 
 * JSON Response contains EB1 or EB3 object with:
 *   - API: Active Power Import (W)
 *   - APE: Active Power Export (W)
 *   - VL1, VL2, VL3: Voltage per phase (V)
 *   - CL1, CL2, CL3: Current per phase (A)
 *   - TEI: Total Energy Import (kWh)
 *   - TEE: Total Energy Export (kWh)
 *   - PF: Power Factor
 *   - FR: Frequency (Hz)
 * 
 * Grid Power Convention:
 *   - Positive = importing from grid
 *   - Negative = exporting to grid
 *   
 * Reference: https://github.com/nikito7/easyhan
 */
class EasyHanHttpSource : public EnergySource {
public:
    EasyHanHttpSource(const char* ip) : ip_(ip) {}

    void begin() override {
        Serial.printf("[Source] EasyHAN HTTP initialized at %s\n", ip_.c_str());
    }

    void loop() override {
        uint32_t interval = (consecutive_errors_ > 3) ? 15000 : 5000;
        if (millis() - last_poll_ > interval) {
            poll();
            last_poll_ = millis();
        }
    }

    float getPvPower() const override { return 0; }  // Smart meter doesn't have PV
    float getGridPower() const override { return grid_power_; }
    float getBatterySOC() const override { return 0; }
    float getBatteryPower() const override { return 0; }
    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    
    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power = false,
            .has_soc = false,
            .has_ess_power = false,
            .has_max_charge_power = false
        };
    }
    
    const char* getName() const override { return "EasyHAN"; }
    bool hasError() const override { return has_error_; }
    bool isOnline() override { return online_; }
    
    // Additional getters for EasyHAN specific data
    float getVoltageL1() const { return voltage_l1_; }
    float getVoltageL2() const { return voltage_l2_; }
    float getVoltageL3() const { return voltage_l3_; }
    float getCurrentL1() const { return current_l1_; }
    float getCurrentL2() const { return current_l2_; }
    float getCurrentL3() const { return current_l3_; }
    float getPowerFactor() const { return power_factor_; }
    float getFrequency() const { return frequency_; }
    float getTotalEnergyImport() const { return total_energy_import_; }
    float getTotalEnergyExport() const { return total_energy_export_; }
    int getPowerImport() const { return power_import_; }
    int getPowerExport() const { return power_export_; }

private:
    void poll() {
        HTTPClient http;
        WiFiClient client;
        client.setTimeout(2000);
        
        String url = "http://" + ip_ + "/cm?cmnd=Status%208";
        
        http.setTimeout(2000);
        http.begin(client, url);
        
        int httpCode = http.GET();
        if (httpCode == HTTP_CODE_OK) {
            String payload = http.getString();
            JsonDocument doc;
            DeserializationError error = deserializeJson(doc, payload);
            
            if (!error) {
                // Response format: {"StatusSNS":{"Time":"...","EB1":{...}}} or EB3 for 3-phase
                JsonObject statusSNS = doc["StatusSNS"];
                
                // Try EB1 (mono) or EB3 (tri-phase)
                JsonObject eb = statusSNS["EB1"];
                if (eb.isNull()) {
                    eb = statusSNS["EB3"];
                }
                
                if (!eb.isNull()) {
                    // Power readings (W)
                    power_import_ = eb["API"] | 0;  // Active Power Import
                    power_export_ = eb["APE"] | 0;  // Active Power Export
                    
                    // Grid power: positive = import, negative = export
                    // For diverter, we want positive when exporting (excess power)
                    grid_power_ = (float)(power_import_ - power_export_);
                    
                    // Voltage (V)
                    voltage_l1_ = eb["VL1"] | 0.0f;
                    voltage_l2_ = eb["VL2"] | 0.0f;
                    voltage_l3_ = eb["VL3"] | 0.0f;
                    
                    // Current (A)
                    current_l1_ = eb["CL1"] | 0.0f;
                    current_l2_ = eb["CL2"] | 0.0f;
                    current_l3_ = eb["CL3"] | 0.0f;
                    
                    // Energy totals (kWh)
                    total_energy_import_ = eb["TEI"] | 0.0f;
                    total_energy_export_ = eb["TEE"] | 0.0f;
                    
                    // Power factor and frequency
                    power_factor_ = eb["PF"] | 0.0f;
                    frequency_ = eb["FR"] | 0.0f;
                    
                    online_ = true;
                    has_error_ = false;
                    consecutive_errors_ = 0;
                    
                    // Debug
                    // Serial.printf("[EasyHAN] Import: %dW, Export: %dW, Grid: %.0fW\n", 
                    //               power_import_, power_export_, grid_power_);
                } else {
                    handleError();
                }
            } else {
                handleError();
            }
        } else {
            handleError();
        }
        
        http.end();
        client.stop();  // Explicit socket release
    }
    
    void handleError() {
        consecutive_errors_++;
        if (consecutive_errors_ > 3) {
            has_error_ = true;
            online_ = false;
        }
    }

    String ip_;
    float grid_power_ = 0;
    
    // EasyHAN specific data
    float voltage_l1_ = 0, voltage_l2_ = 0, voltage_l3_ = 0;
    float current_l1_ = 0, current_l2_ = 0, current_l3_ = 0;
    float power_factor_ = 0;
    float frequency_ = 0;
    float total_energy_import_ = 0;
    float total_energy_export_ = 0;
    int power_import_ = 0;
    int power_export_ = 0;
    
    uint32_t last_poll_ = 0;
    bool online_ = false;
    bool has_error_ = false;
    int consecutive_errors_ = 0;
};

#endif
