#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>
#include <WiFi.h>
#include <DNSServer.h>
#include "config.h"

/**
 * @file wifi_manager.h
 * @brief Gestão de conectividade WiFi
 */

class WiFiManager {
public:
    WiFiManager() = default;
    ~WiFiManager() = default;
    
    /**
     * Inicializa WiFi em modo STA com fallback a AP
     */
    void init(const WiFiConfig& config);
    
    /**
     * Inicia modo AP (Access Point) para configuração
     */
    void startAP(const char* ssid = "SolarDiverter-Setup");
    
    /**
     * Conecta a uma rede WiFi conhecida
     */
    bool connect(const char* ssid, const char* password, uint32_t timeout_ms);
    
    /**
     * Tenta conectar mantendo o AP ativo (para setup)
     * Retorna o IP obtido ou string vazia se falhou
     */
    String tryConnectKeepAP(const char* ssid, const char* password, uint32_t timeout_ms = 15000);
    
    /**
     * Atualiza estado da conexão (chamar no loop)
     */
    void update();
    
    /**
     * Verifica se está conectado
     */
    bool isConnected() const { return WiFi.status() == WL_CONNECTED; }
    
    /**
     * Obtém o IP local
     */
    String getLocalIP() const { return WiFi.localIP().toString(); }

    /**
     * Inicia scan assíncrono de redes WiFi
     */
    void startAsyncScan();

    /**
     * Retorna resultado do scan em JSON. 
     * Retorna {"status":"scanning"} se ainda em progresso.
     */
    String getScanResults();

    /**
     * Scan síncrono (legado) - bloqueia durante ~5s
     */
    String scanNetworks();
    
    /**
     * Desconecta
     */
    void disconnect();

private:
    WiFiConfig config_;
    DNSServer dns_server_;
    bool ap_active_ = false;
    bool connecting_ = false;
    bool scan_in_progress_ = false;
    uint8_t scan_retry_count_ = 0;  // Retries do scan — 1º scan pós-arranque do AP falha com frequência
    String cached_scan_results_ = "[]";
};

#endif // WIFI_MANAGER_H
