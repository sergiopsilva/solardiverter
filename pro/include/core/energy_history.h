#ifndef ENERGY_HISTORY_H
#define ENERGY_HISTORY_H

#include <Arduino.h>
#include "system_state.h"

/**
 * @file energy_history.h
 * @brief Histórico de energia divertida (48h horário + 30 dias diário)
 * 
 * Acumula energia em RAM e persiste em NVS periodicamente.
 * Ring buffers circulares: quando cheios, sobrescrevem o mais antigo.
 */

#define NVS_ENERGY_NAMESPACE "solar_nrg"

class EnergyHistory {
public:
    /**
     * Inicializa e carrega histórico de NVS
     */
    static void init();
    
    /**
     * Chamado a cada ciclo de controlo (~100ms) para acumular energia
     * @param load_power_w Potência da carga (W) = (duty/255) * rated_load
     */
    static void accumulate(float load_power_w);
    
    /**
     * Chamado a cada segundo para verificar transições de hora/dia
     * @param timeinfo Hora atual do sistema
     */
    static void checkTimeTransitions(const struct tm& timeinfo);
    
    /**
     * Salva estado atual em NVS (chamado periodicamente e no shutdown)
     */
    static void saveToNVS();
    
    /**
     * Carrega histórico de NVS
     */
    static void loadFromNVS();
    
    /**
     * Obtém energia de hoje (kWh)
     */
    static float getTodayKWh() { return g_system_state.energy_today_wh / 1000.0f; }
    
    /**
     * Obtém energia da hora atual (Wh)
     */
    static float getCurrentHourWh() { return g_system_state.energy_accumulator_wh; }

    /**
     * Regista uma amostra de SOC a cada 30 minutos
     * @param soc_pct SOC em % (0-100), ignorado se < 0
     */
    static void recordSoc(float soc_pct);

    /**
     * Regista amostras de potência a cada 15 minutos
     * @param load_power_w Potência total da resistência (W)
     * @param pv_w         Produção PV (W)
     * @param grid_w       Potência da rede (W, negativo=exportar)
     * @param temp_water_c Temperatura da água (°C, -1 se não disponível)
     * @param ch_powers_w  Array de 4 potências por canal (W); pode ser nullptr
     */
    static void recordPower(float load_power_w, float pv_w, float grid_w,
                            float temp_water_c = -1.0f,
                            const float* ch_powers_w = nullptr);

private:
    static uint32_t last_accumulate_ms_;
    static bool initialized_;
};

#endif // ENERGY_HISTORY_H
