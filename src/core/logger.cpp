#include "core/../logger.h"
#include <cstdarg>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// Definição da instância global do buffer de logs
LogBuffer g_log_buffer;

// Mutex para serializar logs entre tasks (loop principal core 1 + task MQTT core 0)
static SemaphoreHandle_t g_log_mutex = nullptr;

/**
 * @brief Função central que formata, imprime e armazena uma mensagem de log.
 * 
 * @param level Letra que representa o nível do log (E, W, I, D).
 * @param tag Tag que identifica a origem do log (ex: "CORE", "WIFI").
 * @param format String de formatação (estilo printf).
 * @param ... Argumentos variáveis para a string de formatação.
 */
void log_printf(const char* level, const char* tag, const char* format, ...) {
    char line_buf[LOG_LINE_LENGTH];
    char msg_buf[LOG_LINE_LENGTH - 30]; // Deixar espaço para timestamp, tag, etc.

    // Formatar a mensagem principal
    va_list args;
    va_start(args, format);
    vsnprintf(msg_buf, sizeof(msg_buf), format, args);
    va_end(args);

    // Criar a linha de log completa com metadados (hora NTP se disponível, senão millis)
    struct tm timeinfo;
    if (getLocalTime(&timeinfo, 0)) {
        char time_str[9];
        strftime(time_str, sizeof(time_str), "%H:%M:%S", &timeinfo);
        snprintf(line_buf, sizeof(line_buf), "[%s][%s][%s] %s",
                 time_str,
                 level,
                 tag,
                 msg_buf);
    } else {
        snprintf(line_buf, sizeof(line_buf), "[%lu][%s][%s] %s",
                 millis(),
                 level,
                 tag,
                 msg_buf);
    }

    // Serializar saída entre tasks (evita linhas entrelaçadas e slots perdidos)
    if (g_log_mutex == nullptr) {
        g_log_mutex = xSemaphoreCreateMutex();
    }
    if (g_log_mutex != nullptr) {
        xSemaphoreTake(g_log_mutex, portMAX_DELAY);
    }

    // Imprimir na porta serial
    Serial.println(line_buf);

    // Adicionar ao buffer de memória
    g_log_buffer.add(line_buf);

    if (g_log_mutex != nullptr) {
        xSemaphoreGive(g_log_mutex);
    }
}
