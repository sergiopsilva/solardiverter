#ifndef ENERGY_SOURCE_H
#define ENERGY_SOURCE_H

#include <Arduino.h>

/**
 * @brief Interface base para diferentes fontes de energia (Inversores e Meters)
 */

struct EnergySourceCapabilities {
    bool has_export_power = false;
    bool has_pv_power = false;
    bool has_soc = false;
    bool has_ess_power = false;
    bool has_max_charge_power = false;
    bool has_phase_data = false;  // True se fornece dados por fase (trifásico)

    EnergySourceCapabilities(bool export_power, bool pv_power, bool soc, bool ess_power, bool max_charge_power, bool phase_data = false)
        : has_export_power(export_power), has_pv_power(pv_power), has_soc(soc), has_ess_power(ess_power), has_max_charge_power(max_charge_power), has_phase_data(phase_data) {}
};

class EnergySource {
public:
    virtual ~EnergySource() {}

    virtual void begin() = 0;
    virtual void loop() = 0;

    // Métodos de leitura de dados
    virtual float getPvPower() const = 0;
    virtual float getGridPower() const = 0;
    virtual float getBatterySOC() const = 0;
    virtual float getBatteryPower() const = 0;
    virtual float getMaxBatteryChargePowerW() const = 0;
    virtual EnergySourceCapabilities capabilities() const = 0;
    virtual const char* getName() const = 0;

    // Estado de comunicação
    virtual bool hasError() const { return false; }  // Indica se há erro de comunicação
    virtual bool isOnline() { return !hasError(); }  // Atalho para verificar se está online
    virtual uint8_t getConsecutiveFailures() const { return 0; }  // Falhas consecutivas de leitura
    
    // Data freshness tracking (for slow-updating sources)
    // Returns millis() timestamp of last actual data update
    // Default: return millis() (always fresh) - override for slow sources
    virtual uint32_t getLastUpdateMs() const { return millis(); }
    
    // Dados por fase (para sistemas trifásicos)
    // Default: retorna 0 (sem dados de fase)
    virtual float getPhase1Power() const { return 0.0f; }
    virtual float getPhase2Power() const { return 0.0f; }
    virtual float getPhase3Power() const { return 0.0f; }
    virtual float getPhaseMargin() const { return 0.0f; }  // Margem disponível na fase do diverter

    // Consumo total da casa (e.g. Victron reg 817+818+819)
    // Default: retorna 0 (source não suporta leitura de consumo)
    virtual float getHousePower() const { return 0.0f; }
};

#endif // ENERGY_SOURCE_H
