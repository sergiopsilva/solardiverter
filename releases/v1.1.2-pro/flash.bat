@echo off
echo ========================================
echo   Solar Diverter v1.1.2-pro Flash
echo ========================================
echo.

set /p port="Digite a porta COM (exemplo: COM4): "
if "%port%"=="" set port=COM4

echo.
echo Apagando flash...
esptool.exe --chip esp32 --port %port% --baud 460800 --before default_reset --after hard_reset erase_flash

echo.
echo Gravando firmware PRO...
esptool.exe --chip esp32 --port %port% --baud 460800 --before default_reset --after hard_reset write_flash ^
  0x1000 bootloader.bin ^
  0x8000 partitions.bin ^
  0xe000 boot_app0.bin ^
  0x10000 firmware_pro.bin ^
  0x310000 spiffs.bin

echo.
echo ========================================
echo   Flash PRO concluido com sucesso!
echo   
echo   IMPORTANTE: Ative a licenca PRO
echo   na interface web apos configuracao
echo   inicial do WiFi.
echo   
echo   Dispositivo a reiniciar...
echo ========================================
pause