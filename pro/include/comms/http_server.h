#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

#include <Arduino.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include "config.h"
#include "system_state.h"

/**
 * @file http_server.h
 * @brief Web server para configuração e monitoring
 */

class WiFiManager;

class HTTPServer {
public:
    HTTPServer();
    ~HTTPServer() = default;
    
    /**
     * Inicia o servidor web na porta 80
     */
    void begin(WiFiManager* wifi_mgr);
    
    /**
     * Processa pedidos web (chamar no loop)
     */
    void handleClient();
    
    /**
     * Verifica se há restart pendente (após setup WiFi)
     */
    void checkPendingRestart();
    
    /**
     * Atualiza estado do sistema para JSON
     */
    void updateSystemState(const SystemState& state);

private:
    WebServer server_;
    SystemState last_state_;
    WiFiManager* wifi_mgr_ = nullptr;
    
    // Rate limiting (DoS protection)
    static constexpr uint8_t MAX_REQUESTS_PER_SECOND = 25;
    static constexpr uint16_t RATE_LIMIT_WINDOW_MS = 1000;
    uint32_t request_timestamps_[MAX_REQUESTS_PER_SECOND] = {0};
    uint8_t request_index_ = 0;
    uint32_t blocked_until_ms_ = 0;
    
    // Brute-force protection (auth failures) — POR IP (build 11)
    // Um cliente sem credenciais bloqueia-se a si próprio, sem bloquear os restantes
    static constexpr uint8_t MAX_AUTH_FAILURES = 3;           // Max failures before lockout
    static constexpr uint32_t AUTH_LOCKOUT_MS = 25000;        // 25 second lockout
    static constexpr uint16_t AUTH_FAIL_DELAY_MS = 2000;      // 2s delay per failed attempt
    static constexpr uint32_t AUTH_FAILURE_WINDOW_MS = 300000; // 5 min window to count failures
    static constexpr uint8_t MAX_AUTH_TRACKERS = 4;           // IPs rastreados em simultâneo

    struct AuthTracker {
        IPAddress ip;                 // 0.0.0.0 = slot livre
        uint8_t failures = 0;
        uint32_t first_failure_ms = 0;
        uint32_t locked_until_ms = 0;
    };
    AuthTracker auth_trackers_[MAX_AUTH_TRACKERS];
    
    // OTA upload auth tracking
    bool ota_auth_failed_ = false;
    bool ota_fw_upload_started_ = false;      // v2.0: proteção contra POST vazio que reiniciava o dispositivo
    bool ota_spiffs_upload_started_ = false;

    // v2.0 build 14: backup de /config.json durante update SPIFFS — a partição
    // inteira é substituída (apagava a config estendida: PV secundário, Boost, etc.)
    String spiffs_config_backup_;
    void restoreSpiffsConfigBackup();
    
    // Auth check - returns true if request is authorized
    bool checkAuth();
    
    // Rate limiting check - returns true if request should be allowed
    bool checkRateLimit();
    
    // Input sanitization - removes dangerous characters from strings
    static void sanitizeString(char* str, size_t max_len);
    
    // Check if client supports gzip encoding
    bool clientAcceptsGzip();
    
    // Serve a gzipped static file with fallback
    void serveGzipFile(const char* gzPath, const char* fallbackPath, const char* mimeType);
    
    // Handlers
    void handleRoot();
    void handleStatus();
    void handleScan();
    void handleScanSensors();
    void handleSetupConfig();
    void handleConfig();
    void handleConfigPost();
    void handleLogs();
    void handleNotFound();
    void handleCaptivePortal();
};

#endif // HTTP_SERVER_H
