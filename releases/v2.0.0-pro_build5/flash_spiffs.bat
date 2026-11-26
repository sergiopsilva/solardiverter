@echo off
REM ============================================================
REM SolarDiverter PRO v2.0.0 - Flash APENAS SPIFFS (Web UI)
REM ============================================================
REM Uso:   flash_spiffs.bat            (deteta a porta COM sozinho)
REM        flash_spiffs.bat COM4       (porta manual)
REM
REM Grava APENAS a particao SPIFFS (Web UI) em 0x310000.
REM NAO apaga a flash, NAO toca no firmware nem no bootloader.
REM As credenciais WiFi sobrevivem (guardadas no NVS).
REM ============================================================

setlocal enabledelayedexpansion

set SCRIPT_DIR=%~dp0

REM Verificar ficheiros necessarios
if not exist "%SCRIPT_DIR%esptool.exe" (
    echo ERRO: esptool.exe nao encontrado nesta pasta!
    pause
    exit /b 1
)
if not exist "%SCRIPT_DIR%spiffs.bin" (
    echo ERRO: spiffs.bin nao encontrado nesta pasta!
    pause
    exit /b 1
)

REM Porta manual se passada como argumento
if not "%~1"=="" (
    set COM_PORT=%~1
    goto :flash
)

REM --- Auto-deteccao da porta COM (1 a 12) ---
echo.
echo A procurar o dispositivo na porta USB...
for /L %%i in (1,1,12) do (
    if not defined COM_PORT (
        "%SCRIPT_DIR%esptool.exe" --chip esp32 --port COM%%i chip_id >nul 2>&1
        if !ERRORLEVEL! EQU 0 set COM_PORT=COM%%i
    )
)

if not defined COM_PORT (
    echo.
    echo ERRO: nao foi encontrado nenhum dispositivo nas portas COM 1-12.
    echo.
    echo Verifique:
    echo   1. O cabo USB esta ligado ao SolarDiverter?
    echo   2. O dispositivo esta ligado a corrente? (nao basta o USB)
    echo   3. O driver do ESP32 esta instalado?
    echo      (CP210x: https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers)
    echo.
    pause
    exit /b 1
)

echo Encontrado na porta %COM_PORT%
echo.

:flash
echo ============================================================
echo    Flash SPIFFS (Web UI) - porta %COM_PORT%
echo ============================================================
echo.

"%SCRIPT_DIR%esptool.exe" --chip esp32 --port %COM_PORT% --baud 460800 write_flash 0x310000 "%SCRIPT_DIR%spiffs.bin"

if %ERRORLEVEL% EQU 0 (
    echo.
    echo SPIFFS atualizado com sucesso! O dispositivo vai reiniciar.
    echo Aguarde ~30 segundos e abra a interface web normalmente.
    echo.
) else (
    echo.
    echo ERRO NO FLASH! Verifique a porta COM e o cabo USB.
    echo.
)

pause
