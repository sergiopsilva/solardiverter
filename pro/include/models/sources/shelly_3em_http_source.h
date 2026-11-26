#ifndef SHELLY_3EM_HTTP_SOURCE_H
#define SHELLY_3EM_HTTP_SOURCE_H

#include "models/energy_source.h"
#include "config.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>

/**
 * @brief Shelly 3EM Energy Source com suporte a:
 *   - Leitura individual de cada fase (L1, L2, L3)
 *   - Modos de cálculo: TOTAL (soma), FASE_X (individual), AVERAGE (média)
 *   - Proteção de fase para o diverter (limite de potência por fase)
 * 
 * Casos de uso:
 *   - Portugal: TOTAL (saldo entre fases = o que o contador vê)
 *   - Monofásico com 3EM: PHASE_X (só uma pinça entra na contabilidade)
 *   - Conservador: AVERAGE ou fase específica
 */
class Shelly3EMHttpSource : public EnergySource {
public:
    Shelly3EMHttpSource(const char* ip, PhaseCalcMode mode = PhaseCalcMode::TOTAL, 
                        uint8_t diverter_phase = 1, float diverter_phase_max_w = 3680.0f,
                        bool phase_protection_enabled = false,
                        bool pv_mode = false) 
        : ip_(ip), phase_mode_(mode), diverter_phase_(diverter_phase),
          diverter_phase_max_w_(diverter_phase_max_w),
          phase_protection_enabled_(phase_protection_enabled),
          pv_mode_(pv_mode) {}

    void begin() override {
        const char* mode_name[] = {"TOTAL", "PHASE_1", "PHASE_2", "PHASE_3", "AVERAGE"};
        Serial.printf("[Shelly3EM] Initialized at %s | Mode: %s | Diverter Phase: L%d (Max: %.0fW)\n", 
                      ip_.c_str(), mode_name[static_cast<int>(phase_mode_)], 
                      diverter_phase_, diverter_phase_max_w_);
    }

    void loop() override {
        uint32_t interval = (consecutive_failures_ >= 3) ? 60000 : 20000;
        if (millis() - last_poll_ > interval) {
            poll();
            last_poll_ = millis();
        }
    }

    // EnergySource interface
    // Em modo PV: soma das fases conta como produção solar (micro-inversores, inversor 3F sem Modbus)
    float getPvPower() const override {
        // usa fabsf: produção PV é exportação → potência pode ser negativa conforme orientação do CT
        if (pv_mode_) return fabsf(calculated_power_);
        return 0;
    }
    
    /**
     * @brief Retorna a potência da rede conforme modo configurado
     * Valores positivos = importando da rede
     * Valores negativos = exportando para a rede (excedente)
     */
    float getGridPower() const override {
        if (pv_mode_) return 0;
        return calculated_power_;
    }
    
    float getBatterySOC() const override { return 0; }
    float getBatteryPower() const override { return 0; }
    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    
    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = !pv_mode_,
            .has_pv_power = pv_mode_,
            .has_soc = false,
            .has_ess_power = false,
            .has_max_charge_power = false,
            .has_phase_data = true  // Fornece dados por fase
        };
    }
    
    const char* getName() const override { return pv_mode_ ? "Shelly 3EM PV" : "Shelly 3EM HTTP"; }
    bool hasError() const override { return has_error_; }
    bool isOnline() override { return !has_error_; }
    uint32_t getLastUpdateMs() const override { return last_update_ms_; }

    // Override dos métodos de fase da interface EnergySource
    float getPhase1Power() const override { return phase1_power_; }
    float getPhase2Power() const override { return phase2_power_; }
    float getPhase3Power() const override { return phase3_power_; }
    float getPhaseMargin() const override { return getDiverterPhaseMargin(); }
    
    // Métodos específicos adicionais
    float getTotalPower() const { return phase1_power_ + phase2_power_ + phase3_power_; }
    float getAveragePower() const { return getTotalPower() / 3.0f; }
    
    /**
     * @brief Retorna a potência atual na fase do diverter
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
     * @brief Calcula a margem disponível na fase do diverter antes de atingir o limite
     * @return Potência adicional que pode ser consumida (W), ou 0 se já no limite
     */
    float getDiverterPhaseMargin() const {
        if (!phase_protection_enabled_) {
            return 99999.0f; // Sem proteção, margem "infinita"
        }
        float current = getDiverterPhasePower();
        float margin = diverter_phase_max_w_ - current;
        return (margin > 0) ? margin : 0;
    }
    
    /**
     * @brief Calcula a potência alvo para o diverter considerando:
     *   1. Excedente económico (conforme phase_mode_)
     *   2. Margem disponível na fase do diverter (se proteção ativa)
     * @param export_limit_w Limite de exportação desejado (target grid export)
     * @return Potência máxima segura para o diverter (W)
     */
    float calculateDiverterTargetPower(float export_limit_w = 0.0f) const {
        // Camada 1: Excedente económico
        // Nota: getGridPower() já retorna valor negativo quando exporta
        float excess = -calculated_power_ - export_limit_w; // Excedente = exportação - target
        if (excess < 0) excess = 0;
        
        // Camada 2: Proteção de fase (se ativa)
        float phase_margin = getDiverterPhaseMargin();
        
        // O diverter recebe o mínimo entre o excedente e a margem de fase
        return (excess < phase_margin) ? excess : phase_margin;
    }
    
    // Configuração em runtime
    void setPhaseMode(PhaseCalcMode mode) { phase_mode_ = mode; }
    void setDiverterPhase(uint8_t phase) { diverter_phase_ = (phase >= 1 && phase <= 3) ? phase : 1; }
    void setDiverterPhaseMaxW(float max_w) { diverter_phase_max_w_ = max_w; }
    void setPhaseProtectionEnabled(bool enabled) { phase_protection_enabled_ = enabled; }

private:
    void poll() {
        WiFiClient client;
        client.setTimeout(2000);
        HTTPClient http;
        String url = "http://" + ip_ + "/status";

        if (http.begin(client, url)) {
            http.setTimeout(2000);
            int httpCode = http.GET();
            
            if (httpCode == HTTP_CODE_OK) {
                JsonDocument doc;
                DeserializationError error = deserializeJson(doc, http.getStream());
                
                if (!error) {
                    // Shelly 3EM retorna "emeters" array com 3 fases
                    if (doc["emeters"].is<JsonArray>()) {
                        JsonArray emeters = doc["emeters"].as<JsonArray>();
                        
                        if (emeters.size() >= 1) {
                            phase1_power_ = emeters[0]["is_valid"].as<bool>() ? emeters[0]["power"].as<float>() : 0.0f;
                        }
                        if (emeters.size() >= 2) {
                            phase2_power_ = emeters[1]["is_valid"].as<bool>() ? emeters[1]["power"].as<float>() : 0.0f;
                        }
                        if (emeters.size() >= 3) {
                            phase3_power_ = emeters[2]["is_valid"].as<bool>() ? emeters[2]["power"].as<float>() : 0.0f;
                        }
                        
                        // Calcular potência conforme modo configurado
                        calculatePowerByMode();
                        
                        last_update_ms_ = millis();
                        has_error_ = false;
                        consecutive_failures_ = 0;
                        
                        Serial.printf("[Shelly3EM] L1:%.1fW L2:%.1fW L3:%.1fW → Calc:%.1fW (Margin:%.1fW)\n", 
                                      phase1_power_, phase2_power_, phase3_power_,
                                      calculated_power_, getDiverterPhaseMargin());
                    } else {
                        Serial.println("[Shelly3EM] JSON format mismatch (no emeters array)");
                        has_error_ = true;
                        if (consecutive_failures_ < 255) consecutive_failures_++;
                    }
                } else {
                    Serial.printf("[Shelly3EM] JSON Error: %s\n", error.c_str());
                    has_error_ = true;
                    if (consecutive_failures_ < 255) consecutive_failures_++;
                }
            } else {
                Serial.printf("[Shelly3EM] HTTP Error: %d\n", httpCode);
                has_error_ = true;
                if (consecutive_failures_ < 255) consecutive_failures_++;
            }
            http.end();
        } else {
            Serial.println("[Shelly3EM] Connection failed");
            has_error_ = true;
            if (consecutive_failures_ < 255) consecutive_failures_++;
        }
        client.stop();
    }
    
    void calculatePowerByMode() {
        switch (phase_mode_) {
            case PhaseCalcMode::TOTAL:
                // Soma das 3 fases - alinhado com sistema PT (saldo entre fases)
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
                // Média das 3 fases
                calculated_power_ = (phase1_power_ + phase2_power_ + phase3_power_) / 3.0f;
                break;
                
            default:
                calculated_power_ = phase1_power_ + phase2_power_ + phase3_power_;
                break;
        }
    }

    String ip_;
    PhaseCalcMode phase_mode_ = PhaseCalcMode::TOTAL;
    uint8_t diverter_phase_ = 1;
    float diverter_phase_max_w_ = 3680.0f;
    bool phase_protection_enabled_ = false;
    bool pv_mode_ = false;
    
    float phase1_power_ = 0.0f;
    float phase2_power_ = 0.0f;
    float phase3_power_ = 0.0f;
    float calculated_power_ = 0.0f;
    
    uint32_t last_poll_ = 0;
    uint32_t last_update_ms_ = 0;
    bool has_error_ = false;
    uint8_t consecutive_failures_ = 0;
};

#endif // SHELLY_3EM_HTTP_SOURCE_H
