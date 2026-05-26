#ifndef TARIFF_HELPER_H
#define TARIFF_HELPER_H

#include "config.h"

/**
 * @file tariff_helper.h
 * @brief Determina o período tarifário atual com base na hora
 */

class TariffHelper {
public:
    /**
     * Determina o período tarifário atual
     */
    static TariffPeriod getCurrentPeriod(const TariffConfig& tariff, const struct tm& timeinfo) {
        if (tariff.type == TariffType::NONE) return TariffPeriod::UNKNOWN;
        
        int now_mins = timeinfo.tm_hour * 60 + timeinfo.tm_min;
        
        if (tariff.type == TariffType::TRI_HORARIO) {
            // Check super vazio first (most specific)
            if (isInPeriod(now_mins, 
                tariff.super_vazio_start_hour * 60 + tariff.super_vazio_start_min,
                tariff.super_vazio_end_hour * 60 + tariff.super_vazio_end_min)) {
                return TariffPeriod::SUPER_VAZIO;
            }
            // Check ponta periods
            if (isInPeriod(now_mins,
                tariff.ponta1_start_hour * 60 + tariff.ponta1_start_min,
                tariff.ponta1_end_hour * 60 + tariff.ponta1_end_min) ||
                isInPeriod(now_mins,
                tariff.ponta2_start_hour * 60 + tariff.ponta2_start_min,
                tariff.ponta2_end_hour * 60 + tariff.ponta2_end_min)) {
                return TariffPeriod::PONTA;
            }
            // Check vazio
            if (isInPeriod(now_mins,
                tariff.vazio_start_hour * 60 + tariff.vazio_start_min,
                tariff.vazio_end_hour * 60 + tariff.vazio_end_min)) {
                return TariffPeriod::VAZIO;
            }
            // Default for tri-horário: fora de vazio
            return TariffPeriod::FORA_VAZIO;
        }
        
        // Bi-horário
        if (isInPeriod(now_mins,
            tariff.vazio_start_hour * 60 + tariff.vazio_start_min,
            tariff.vazio_end_hour * 60 + tariff.vazio_end_min)) {
            return TariffPeriod::VAZIO;
        }
        return TariffPeriod::FORA_VAZIO;
    }
    
    static const char* periodName(TariffPeriod p) {
        switch (p) {
            case TariffPeriod::VAZIO: return "Vazio";
            case TariffPeriod::FORA_VAZIO: return "Fora Vazio";
            case TariffPeriod::PONTA: return "Ponta";
            case TariffPeriod::SUPER_VAZIO: return "Super Vazio";
            default: return "N/A";
        }
    }

private:
    // Check if now_mins is in [start, end) supporting overnight wrap
    static bool isInPeriod(int now_mins, int start_mins, int end_mins) {
        if (start_mins < end_mins) {
            return (now_mins >= start_mins && now_mins < end_mins);
        } else {
            // Overnight (e.g. 22:00 -> 08:00)
            return (now_mins >= start_mins || now_mins < end_mins);
        }
    }
};

#endif // TARIFF_HELPER_H
