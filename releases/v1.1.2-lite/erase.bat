@echo off
REM ============================================================
REM SolarDiverter LITE v1.1.2 - Erase Flash
REM ============================================================
REM Uso: erase.bat COM_PORT
REM Exemplo: erase.bat COM4
REM
REM AVISO: Apaga TUDO (firmware + configs + filesystem)
REM ============================================================

setlocal enabledelayedexpansion

set SCRIPT_DIR=%~dp0

echo ============================================================
echo      SolarDiverter LITE v1.1.2 - Erase Flash
echo ============================================================
echo.
echo AVISO: Isto vai apagar TODA a flash do ESP32!
echo        (firmware, configuracoes WiFi e filesystem)
echo.

if not exist "%SCRIPT_DIR%esptool.exe" (
    echo ERRO: esptool.exe nao encontrado na pasta!
    pause
    exit /b 1
)

set ESPTOOL_CMD="%SCRIPT_DIR%esptool.exe"

if "%1"=="" (
    echo Uso: erase.bat COM_PORT
    echo Exemplo: erase.bat COM4
    echo.
    set /p COM_PORT="Introduza a porta COM (ex: COM4): "
) else (
    set COM_PORT=%1
)

echo.
echo Porta: %COM_PORT%
echo.
pause

echo.
echo A apagar flash...
%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% --baud 921600 erase_flash

if %ERRORLEVEL% EQU 0 (
    echo.
    echo Flash apagada com sucesso!
    echo Execute flash.bat para reinstalar o firmware.
) else (
    echo.
    echo ERRO ao apagar flash! Verifique a conexao e a porta COM.
)

pause
