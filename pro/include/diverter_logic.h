#pragma once
#include "models/energy_source.h"

namespace DiverterLogic {
    // Calcula a potência recomendada para o diverter
    double calculateDiverterPower(const EnergySource& src, double export_limit_w);
}
