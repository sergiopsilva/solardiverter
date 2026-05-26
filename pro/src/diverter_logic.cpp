#include "models/energy_source.h"
#include "utils.h"
#include <algorithm>
#include <cmath>

namespace DiverterLogic {

constexpr double SOC_DERIVACAO = 95.0; // Pode ser parametrizado

// Função central de cálculo da potência a enviar para o diverter
// Garante fallback e segurança absoluta
// src: fonte de energia (driver)
// export_limit_w: limite de exportação definido pelo utilizador
// Retorna: potência recomendada para o diverter (>=0)
double calculateDiverterPower(const EnergySource& src, double export_limit_w) {
    // 1. Segurança: comunicação
    if (src.hasError() || !const_cast<EnergySource&>(src).isOnline()) return 0.0;
    const auto& cap = src.capabilities();

    // 2. Dados críticos
    // Exportação medida tem sempre prioridade
    if (!cap.has_export_power) return 0.0;
    double exportacao = src.getGridPower(); // + exportação, - importação
    double excesso = exportacao - export_limit_w;

    // NÍVEL 4 — Limite dinâmico disponível (ideal)
    if (cap.has_max_charge_power) {
        double pv_power = cap.has_pv_power ? src.getPvPower() : 0.0;
        double batt_power = cap.has_ess_power ? src.getBatteryPower() : 0.0;
        double max_charge_power = src.getMaxBatteryChargePowerW();
        if (pv_power <= 0 || max_charge_power <= 0) return 0.0;
        excesso = pv_power - export_limit_w;
        double capacidade_restante = max_charge_power - batt_power;
        // Nunca descarregar a bateria
        batt_power = normalizeBatteryPower(batt_power);
        if (batt_power < 0) return 0.0; // Prevent discharge
        if (capacidade_restante <= 0) {
            return std::max(0.0, excesso);
        } else {
            return std::max(0.0, excesso - capacidade_restante);
        }
    }

    // NÍVEL 3 — ESS power disponível mas sem limite dinâmico
    if (cap.has_ess_power) {
        double batt_power = src.getBatteryPower();
        // Nunca descarregar a bateria
        batt_power = normalizeBatteryPower(batt_power);
        if (batt_power < 0) return 0.0; // Prevent discharge
        return std::max(0.0, excesso);
    }

    // NÍVEL 2 — SOC disponível mas sem ESS power
    if (cap.has_soc) {
        double soc = src.getBatterySOC();
        if (soc >= SOC_DERIVACAO) {
            return std::max(0.0, excesso);
        } else {
            return 0.0;
        }
    }

    // NÍVEL 1 — Apenas exportação (fallback universal)
    return std::max(0.0, excesso);
}

} // namespace DiverterLogic
