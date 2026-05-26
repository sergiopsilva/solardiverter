#ifndef SYSTEM_DISPLAY_H
#define SYSTEM_DISPLAY_H

#include <Arduino.h>
#include <SSD1306Wire.h>
#include "pinout.h"
#include "system_state.h"

/**
 * @file oled_display.h
 * @brief Driver para display OLED SSD1306 via I2C
 */

class SystemDisplay {
public:
    SystemDisplay();
    ~SystemDisplay() = default;
    
    /**
     * Inicializa o display OLED
     */
    void init();
    
    /**
     * Limpa o display
     */
    void clear();
    
    /**
     * Atualiza o display (envia buffer para o hardware)
     */
    void refresh();
    
    /**
     * Desenha a tela inicial (splash)
     */
    void drawSplash();
    
    /**
     * Desenha tela de status - Energia
     * @param state Estado global do sistema
     * @param ip Endereço IP local
     * @param source_name Nome da fonte de energia
     * @param source_error Se há erro na fonte
     */
    void drawStatusEnergy(const SystemState& state, const char* ip, const char* source_name, bool source_error);
    
    /**
     * Desenha tela de status - Temperaturas
     * @param state Estado global do sistema
     * @param ip Endereço IP local
     * @param source_name Nome da fonte de energia
     */
    void drawStatusTemperatures(const SystemState& state, const char* ip, const char* source_name);
    
    /**
     * Desenha tela de status completa (deprecated - usa drawStatusEnergy)
     * @param state Estado global do sistema
     * @param ip Endereço IP local
     * @param source_name Nome da fonte de energia
     */
    void drawStatus(const SystemState& state, const char* ip, const char* source_name, bool source_error);
    
    /**
     * Desenha ecrã de modo AP (Configuração)
     */
    void drawAPMode(const char* ssid, const char* ip);    
    /**
     * Desenha tela de erro/aviso
     */
    void drawError(const char* error_msg);

    /**
     * Desenha tela de info - Chip ID e estado PRO
     */
    void drawInfoPage(const SystemState& state, const char* ip);

    /**
     * Desenha tela de BOOST activo (duty %, tempo restante)
     */
    void drawBoost(const SystemState& state);

    void displayOn();
    void displayOff();

private:
    SSD1306Wire display_;
    
    void drawHeader(const SystemState& state, const char* ip, const char* source_name, bool source_error);
};

#endif // SYSTEM_DISPLAY_H
