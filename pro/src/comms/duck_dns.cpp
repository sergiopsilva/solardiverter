#include "comms/duck_dns.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include "logger.h"

#define TAG "DDNS"

void DuckDNSUpdater::begin(const DuckDNSConfig& cfg) {
    cfg_ = cfg;
    last_update_ms_ = 0;
    last_ok_ = false;
}

void DuckDNSUpdater::forceUpdate() {
    force_ = true;
}

void DuckDNSUpdater::update() {
    if (!cfg_.enabled) return;
    if (strlen(cfg_.subdomain) == 0 || strlen(cfg_.token) == 0) return;
    if (WiFi.status() != WL_CONNECTED) return;

    uint32_t now = millis();
    uint32_t interval_ms = (uint32_t)cfg_.interval_min * 60000UL;

    if (!force_ && last_update_ms_ > 0 && (now - last_update_ms_) < interval_ms) return;

    force_ = false;
    last_update_ms_ = now;
    last_ok_ = doUpdate();
}

bool DuckDNSUpdater::doUpdate() {
    // Validação mínima: subdomain e token apenas com caracteres seguros
    for (const char* p = cfg_.subdomain; *p; p++) {
        if (!isalnum((unsigned char)*p) && *p != '-') {
            LOGE(TAG, "Subdomain inválido: caracteres não permitidos");
            return false;
        }
    }
    for (const char* p = cfg_.token; *p; p++) {
        if (!isalnum((unsigned char)*p) && *p != '-') {
            LOGE(TAG, "Token inválido: caracteres não permitidos");
            return false;
        }
    }

    char url[256];
    snprintf(url, sizeof(url),
        "https://www.duckdns.org/update?domains=%s&token=%s&ip=",
        cfg_.subdomain, cfg_.token);

    LOGI(TAG, "Actualizando DuckDNS: %s.duckdns.org", cfg_.subdomain);

    HTTPClient http;
    http.begin(url);
    http.setTimeout(8000);
    int code = http.GET();

    if (code != 200) {
        LOGE(TAG, "HTTP %d", code);
        http.end();
        return false;
    }

    String body = http.getString();
    http.end();
    body.trim();

    bool ok = (body == "OK");
    if (ok) {
        LOGI(TAG, "DuckDNS actualizado com sucesso");
    } else {
        LOGE(TAG, "DuckDNS respondeu: %s", body.c_str());
    }
    return ok;
}
