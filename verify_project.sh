#!/bin/bash
# Script para verificar integridade do projeto SolarDiverter

echo "🔍 SolarDiverter Project Structure Verification"
echo "=============================================="
echo ""

# Cores
GREEN='\033[0;32m'
RED='\033[0;31m'
NC='\033[0m'

# Array de ficheiros necessários
FILES=(
    # Configuração
    "platformio.ini:PlatformIO config"
    ".gitignore:Git ignore rules"
    "config.example.ini:Config example"
    
    # Documentação
    "README.md:Main documentation"
    "ARCHITECTURE.md:System design"
    "BUILD.md:Build instructions"
    "TROUBLESHOOTING.md:Troubleshooting guide"
    "FAQ.md:Frequently asked questions"
    "PROJECT_SUMMARY.md:Project overview"
    
    # Headers principais
    "include/pinout.h:GPIO definitions"
    "include/config.h:Configuration structures"
    "include/system_state.h:Global state"
    "include/version.h:Version info"
    
    # Core headers
    "include/core/system_core.h:System core"
    "include/core/watchdog.h:Watchdog timer"
    
    # Driver headers
    "include/drivers/pwm_driver.h:PWM driver"
    "include/drivers/temperature_sensor.h:Temperature sensor"
    "include/drivers/led_driver.h:LED driver"
    "include/drivers/button_driver.h:Button driver"
    "include/drivers/relay_driver.h:Relay driver"
    
    # Comms headers
    "include/comms/wifi_manager.h:WiFi manager"
    "include/comms/mqtt_manager.h:MQTT manager"
    "include/comms/http_server.h:HTTP server"
    "include/comms/shelly_em.h:Shelly EM driver"
    "include/comms/shelly_3em.h:Shelly 3EM driver"
    "include/comms/inverter.h:Inverter driver"
    
    # UI headers
    "include/ui/oled_display.h:OLED display"
    
    # Tasks headers
    "include/tasks/load_control.h:Load control"
    
    # Main sources
    "src/main.cpp:Main program"
    
    # Core sources
    "src/core/system_core.cpp:System core implementation"
    "src/core/watchdog.cpp:Watchdog implementation"
    
    # Driver sources
    "src/drivers/pwm_driver.cpp:PWM implementation"
    "src/drivers/temperature_sensor.cpp:Temperature sensor implementation"
    "src/drivers/led_driver.cpp:LED implementation"
    "src/drivers/button_driver.cpp:Button implementation"
    "src/drivers/relay_driver.cpp:Relay implementation"
    
    # Comms sources
    "src/comms/wifi_manager.cpp:WiFi implementation"
    "src/comms/mqtt_manager.cpp:MQTT implementation"
    "src/comms/http_server.cpp:HTTP server implementation"
    "src/comms/shelly_em.cpp:Shelly EM implementation"
    "src/comms/shelly_3em.cpp:Shelly 3EM implementation"
    "src/comms/inverter.cpp:Inverter implementation"
    
    # UI sources
    "src/ui/oled_display.cpp:OLED implementation"
    
    # Tasks sources
    "src/tasks/load_control.cpp:Load control implementation"
    
    # Web UI
    "data/index.html:Web UI main page"
    "data/style.css:Web UI styling"
    "data/script.js:Web UI JavaScript"
    
    # Flash scripts
    "esptool/flash.bat:Windows flash script"
    "esptool/flash.sh:Linux/macOS flash script"
)

# Verificar ficheiros
FOUND=0
MISSING=0

for file_info in "${FILES[@]}"; do
    FILE=$(echo "$file_info" | cut -d: -f1)
    DESC=$(echo "$file_info" | cut -d: -f2)
    
    if [ -f "$FILE" ]; then
        echo -e "${GREEN}✓${NC} $FILE"
        ((FOUND++))
    else
        echo -e "${RED}✗${NC} $FILE (MISSING)"
        ((MISSING++))
    fi
done

echo ""
echo "=============================================="
echo "Total: $((FOUND + MISSING)) ficheiros"
echo -e "${GREEN}Encontrados: $FOUND${NC}"
if [ $MISSING -gt 0 ]; then
    echo -e "${RED}Faltam: $MISSING${NC}"
else
    echo -e "${GREEN}Nenhum ficheiro falta! ✓${NC}"
fi
echo ""

# Estatísticas de código
if command -v wc &> /dev/null; then
    echo "📊 Estatísticas:"
    echo ""
    
    # Contar linhas de código
    echo "Headers (.h):"
    wc -l include/*/*.h include/*.h 2>/dev/null | tail -1
    
    echo ""
    echo "Código (.cpp):"
    wc -l src/*/*.cpp src/*.cpp 2>/dev/null | tail -1
    
    echo ""
    echo "Documentação (.md):"
    wc -l *.md 2>/dev/null | tail -1
    
    echo ""
    echo "Web UI:"
    wc -l data/* 2>/dev/null | tail -1
fi

echo ""
echo "✅ Verificação concluída!"
