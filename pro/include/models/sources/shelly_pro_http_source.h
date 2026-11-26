#pragma once
/**
 * @file shelly_pro_http_source.h
 * @brief Shelly Pro 3EM / Pro EM 50 (Gen2/Gen3 API) energy source
 * 
 * Uses Gen2/Gen3 RPC API: GET /rpc/Shelly.GetStatus
 * Supports two hardware variants automatically:
 *   Format A (EM component):  em:0  → a_act_power / b_act_power / c_act_power
 *   Format B (EM1 components): em1:0 / em1:1 / em1:2 → act_power
 * Negative power = exporting to grid
 */

#include "models/energy_source.h"
#include "config.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

class ShellyProHttpSource : public EnergySource {
public:
    ShellyProHttpSource(const String& ip, PhaseCalcMode mode = PhaseCalcMode::TOTAL,
                        uint8_t diverter_phase = 1, float diverter_phase_max_w = 3680.0f,
                        bool phase_protection_enabled = false,
                        bool pv_mode = false) 
        : ip_(ip), phase_mode_(mode), diverter_phase_(diverter_phase),
          diverter_phase_max_w_(diverter_phase_max_w),
          phase_protection_enabled_(phase_protection_enabled),
          pv_mode_(pv_mode), lastPoll_(0) {
        endpoint_ = "http://" + ip_ + "/rpc/Shelly.GetStatus";
    }

    void begin() override {
        const char* mode_name[] = {"TOTAL", "PHASE_1", "PHASE_2", "PHASE_3", "AVERAGE"};
        Serial.printf("[ShellyPro3EM] Initialized at %s | Mode: %s | Diverter Phase: L%d (Max: %.0fW)\n", 
                      ip_.c_str(), mode_name[static_cast<int>(phase_mode_)], 
                      diverter_phase_, diverter_phase_max_w_);
        loop();
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 60000 : 20000;
        if (millis() - lastPoll_ < interval) return; // Rate limit
        lastPoll_ = millis();

        HTTPClient http;
        WiFiClient client;
        client.setTimeout(2000);
        http.setTimeout(2000);
        http.begin(client, endpoint_);
        
        int httpCode = http.GET();
        if (httpCode != HTTP_CODE_OK) {
            http.end();
            client.stop();
            online_ = false;
            has_error_ = true;
            consecutive_failures_++;
            return;
        }

        String payload = http.getString();
        http.end();
        client.stop();

        // Parse JSON response
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, payload);
        if (error) {
            Serial.printf("[ShellyPro3EM] JSON Error: %s\n", error.c_str());
            online_ = false;
            has_error_ = true;
            consecutive_failures_++;
            return;
        }

        // --- Format A: EM component (classic Shelly Pro 3EM) ---
        // /rpc/Shelly.GetStatus → "em:0": {"a_act_power":X, "b_act_power":Y, "c_act_power":Z}
        JsonVariant va = doc["em:0"]["a_act_power"];
        JsonVariant vb = doc["em:0"]["b_act_power"];
        JsonVariant vc = doc["em:0"]["c_act_power"];

        if (!va.isNull() && !vb.isNull() && !vc.isNull()) {
            phase1_power_ = va.as<float>();
            phase2_power_ = vb.as<float>();
            phase3_power_ = vc.as<float>();
            calculatePowerByMode();
            last_update_ms_ = millis();
            online_ = true; has_error_ = false; consecutive_failures_ = 0;
            Serial.printf("[ShellyPro3EM/EM] L1:%.1fW L2:%.1fW L3:%.1fW → Calc:%.1fW\n",
                          phase1_power_, phase2_power_, phase3_power_, calculated_power_);
            return;
        }

        // --- Format B: EM1 components (Shelly Pro 3EM EM1 variant) ---
        // /rpc/Shelly.GetStatus → "em1:0":{"act_power":X}, "em1:1":{...}, "em1:2":{...}
        JsonVariant v0 = doc["em1:0"]["act_power"];
        JsonVariant v1 = doc["em1:1"]["act_power"];
        JsonVariant v2 = doc["em1:2"]["act_power"];

        if (!v0.isNull()) {
            phase1_power_ = v0.as<float>();
            phase2_power_ = v1.isNull() ? 0.0f : v1.as<float>();
            phase3_power_ = v2.isNull() ? 0.0f : v2.as<float>();
            calculatePowerByMode();
            last_update_ms_ = millis();
            online_ = true; has_error_ = false; consecutive_failures_ = 0;
            Serial.printf("[ShellyPro3EM/EM1] L1:%.1fW L2:%.1fW L3:%.1fW → Calc:%.1fW\n",
                          phase1_power_, phase2_power_, phase3_power_, calculated_power_);
            return;
        }

        // Neither format matched
        Serial.println("[ShellyPro3EM] JSON format unknown (no em:0 nor em1:0 found)");
        online_ = false;
        has_error_ = true;
        consecutive_failures_++;
    }

    // EnergySource interface
    // In PV mode: sum of phases counts as solar production (micro-inverters, 3-phase inverter without Modbus)
    float getPvPower() const override {
        // usa fabsf: produção PV é exportação → potência pode ser negativa conforme orientação do CT
        if (pv_mode_) return fabsf(calculated_power_);
        return 0;
    }
    
    /**
     * @brief Returns grid power according to configured mode
     * Positive values = importing from grid
     * Negative values = exporting to grid (surplus)
     */
    float getGridPower() const override {
        if (pv_mode_) return 0;
        return calculated_power_;
    }

    float getBatterySOC() const override {
        return 0; // No battery
    }

    float getBatteryPower() const override {
        return 0; // No battery
    }
    
    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    
    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = !pv_mode_,
            .has_pv_power = pv_mode_,
            .has_soc = false,
            .has_ess_power = false,
            .has_max_charge_power = false,
            .has_phase_data = true  // Provides per-phase data
        };
    }

    const char* getName() const override {
        return pv_mode_ ? "Shelly Pro 3EM PV" : "Shelly Pro 3EM";
    }

    bool hasError() const override {
        return has_error_;
    }

    bool isOnline() override {
        return online_;
    }
    
    uint32_t getLastUpdateMs() const override { return last_update_ms_; }

    // Override phase methods from EnergySource interface
    float getPhase1Power() const override { return phase1_power_; }
    float getPhase2Power() const override { return phase2_power_; }
    float getPhase3Power() const override { return phase3_power_; }
    float getPhaseMargin() const override { return getDiverterPhaseMargin(); }
    
    // Additional specific methods
    float getTotalPower() const { return phase1_power_ + phase2_power_ + phase3_power_; }
    float getAveragePower() const { return getTotalPower() / 3.0f; }
    
    /**
     * @brief Returns current power on the diverter's phase
     */
    float getDiverterPhasePower() const {
        switch (diverter_phase_) {
            case 1: return phase1_power_;
            case 2: return phase2_power_;
            case 3: return phase3_power_;
            default: return phase1_power_;
        }
    }
    
    /**
     * @brief Calculates available margin on diverter's phase before reaching limit
     * @return Additional power that can be consumed (W), or 0 if already at limit
     */
    float getDiverterPhaseMargin() const {
        if (!phase_protection_enabled_) {
            return 99999.0f; // No protection, "infinite" margin
        }
        float current = getDiverterPhasePower();
        float margin = diverter_phase_max_w_ - current;
        return (margin > 0) ? margin : 0;
    }
    
    /**
     * @brief Calculates target power for diverter considering:
     *   1. Economic surplus (according to phase_mode_)
     *   2. Available margin on diverter's phase (if protection active)
     * @param export_limit_w Desired export limit (target grid export)
     * @return Maximum safe power for diverter (W)
     */
    float calculateDiverterTargetPower(float export_limit_w = 0.0f) const {
        // Layer 1: Economic surplus
        // Note: getGridPower() already returns negative value when exporting
        float excess = -calculated_power_ - export_limit_w; // Surplus = export - target
        if (excess < 0) excess = 0;
        
        // Layer 2: Phase protection (if active)
        float phase_margin = getDiverterPhaseMargin();
        
        // Diverter receives minimum between surplus and phase margin
        return (excess < phase_margin) ? excess : phase_margin;
    }
    
    // Runtime configuration
    void setPhaseMode(PhaseCalcMode mode) { phase_mode_ = mode; }
    void setDiverterPhase(uint8_t phase) { diverter_phase_ = (phase >= 1 && phase <= 3) ? phase : 1; }
    void setDiverterPhaseMaxW(float max_w) { diverter_phase_max_w_ = max_w; }
    void setPhaseProtectionEnabled(bool enabled) { phase_protection_enabled_ = enabled; }

private:
    void calculatePowerByMode() {
        switch (phase_mode_) {
            case PhaseCalcMode::TOTAL:
                // Sum of 3 phases - aligned with PT system (balance between phases)
                calculated_power_ = phase1_power_ + phase2_power_ + phase3_power_;
                break;
                
            case PhaseCalcMode::PHASE_1:
                calculated_power_ = phase1_power_;
                break;
                
            case PhaseCalcMode::PHASE_2:
                calculated_power_ = phase2_power_;
                break;
                
            case PhaseCalcMode::PHASE_3:
                calculated_power_ = phase3_power_;
                break;
                
            case PhaseCalcMode::AVERAGE:
                // Average of 3 phases
                calculated_power_ = (phase1_power_ + phase2_power_ + phase3_power_) / 3.0f;
                break;
                
            default:
                calculated_power_ = phase1_power_ + phase2_power_ + phase3_power_;
                break;
        }
    }

    String ip_;
    String endpoint_;
    PhaseCalcMode phase_mode_ = PhaseCalcMode::TOTAL;
    uint8_t diverter_phase_ = 1;
    float diverter_phase_max_w_ = 3680.0f;
    bool phase_protection_enabled_ = false;
    bool pv_mode_ = false;
    
    unsigned long lastPoll_;
    uint32_t last_update_ms_ = 0;
    bool online_ = false;
    bool has_error_ = false;
    uint8_t consecutive_failures_ = 0;
    
    float phase1_power_ = 0.0f;
    float phase2_power_ = 0.0f;
    float phase3_power_ = 0.0f;
    float calculated_power_ = 0.0f;
};
