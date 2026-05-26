#ifndef LOGGER_H
#define LOGGER_H

#include <Arduino.h>
#include <cstring>

/**
 * @file logger.h
 * @brief Sistema de logs centralizado para o SolarDiverter com buffer em memória.
 * 
 * NOTA: Usa buffer de char fixo para evitar fragmentação de heap.
 * Crítico para estabilidade a longo prazo (meses de uptime).
 */

// --- Configuração do Buffer de Logs ---
constexpr size_t LOG_BUFFER_SIZE = 50;   // Número de linhas de log a manter
constexpr size_t LOG_LINE_LENGTH = 128;  // Comprimento máximo de uma linha

// --- Classe para gerir o buffer circular de logs (memória fixa) ---
class LogBuffer {
public:
    LogBuffer() : current_pos_(0), is_full_(false) {
        // Inicializa buffer com zeros
        memset(buffer_, 0, sizeof(buffer_));
    }

    // Adiciona uma nova entrada de log
    void add(const char* log_line) {
        strncpy(buffer_[current_pos_], log_line, LOG_LINE_LENGTH - 1);
        buffer_[current_pos_][LOG_LINE_LENGTH - 1] = '\0';  // Garantir terminação
        current_pos_ = (current_pos_ + 1) % LOG_BUFFER_SIZE;
        if (current_pos_ == 0) {
            is_full_ = true;
        }
    }

    // Retorna todos os logs como uma única String, do mais antigo para o mais recente
    // NOTA: Esta é a única alocação dinâmica, apenas quando logs são solicitados via API
    String getLogs() {
        size_t count = is_full_ ? LOG_BUFFER_SIZE : current_pos_;
        String result;
        result.reserve(count * (LOG_LINE_LENGTH + 1));  // Pre-reserve para minimizar reallocs
        size_t start_pos = is_full_ ? current_pos_ : 0;

        for (size_t i = 0; i < count; ++i) {
            size_t index = (start_pos + i) % LOG_BUFFER_SIZE;
            if (buffer_[index][0] != '\0') {
                result += buffer_[index];
                result += '\n';
            }
        }
        return result;
    }

private:
    char buffer_[LOG_BUFFER_SIZE][LOG_LINE_LENGTH];  // Buffer fixo ~6.4KB
    size_t current_pos_;
    bool is_full_;
};

// Instância global do buffer de logs
extern LogBuffer g_log_buffer;

// --- Níveis de Log ---
enum class LogLevel {
    LOG_NONE,
    LOG_ERROR,
    LOG_WARN,
    LOG_INFO,
    LOG_DEBUG
};

// Nível de log atual - pode ser alterado via build flag
// Em produção: -D LOG_LEVEL_RELEASE=1 para reduzir logs
#ifdef LOG_LEVEL_RELEASE
    #define CURRENT_LOG_LEVEL LogLevel::LOG_WARN   // Produção: só WARN e ERROR
#else
    #define CURRENT_LOG_LEVEL LogLevel::LOG_INFO   // Debug: INFO e acima
#endif

// --- Função central de logging ---
void log_printf(const char* level, const char* tag, const char* format, ...);

// --- Macros de Logging ---
#define LOGE(tag, format, ...) if (CURRENT_LOG_LEVEL >= LogLevel::LOG_ERROR) { log_printf("E", tag, format, ##__VA_ARGS__); }
#define LOGW(tag, format, ...) if (CURRENT_LOG_LEVEL >= LogLevel::LOG_WARN)  { log_printf("W", tag, format, ##__VA_ARGS__); }
#define LOGI(tag, format, ...) if (CURRENT_LOG_LEVEL >= LogLevel::LOG_INFO)  { log_printf("I", tag, format, ##__VA_ARGS__); }
#define LOGD(tag, format, ...) if (CURRENT_LOG_LEVEL >= LogLevel::LOG_DEBUG) { log_printf("D", tag, format, ##__VA_ARGS__); }

#endif
