#pragma once
#include <Arduino.h>
#include "config.h"

/**
 * DuckDNSUpdater — actualiza o IP público no DuckDNS periodicamente.
 * Chama https://www.duckdns.org/update?domains=X&token=Y a cada N minutos.
 * Não bloqueia o loop: usa millis() para temporização.
 */
class DuckDNSUpdater {
public:
    DuckDNSUpdater() = default;

    /** Chamar uma vez após carregar config. */
    void begin(const DuckDNSConfig& cfg);

    /** Chamar no loop principal (não bloqueia). */
    void update();

    /** Forçar actualização imediata (ex: após guardar nova config). */
    void forceUpdate();

    /** Devolve true se a última actualização foi bem-sucedida. */
    bool lastOK() const { return last_ok_; }

    /** Timestamp da última actualização (millis). */
    uint32_t lastUpdateMs() const { return last_update_ms_; }

private:
    DuckDNSConfig cfg_;
    uint32_t last_update_ms_ = 0;
    bool last_ok_ = false;
    bool force_ = false;

    bool doUpdate();
};
