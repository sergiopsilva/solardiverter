@echo off
REM ============================================================
REM SolarDiverter LITE - Erase Flash
REM ============================================================
REM Uso: erase.bat COM_PORT
REM Exemplo: erase.bat COM10
REM ============================================================

setlocal enabledelayedexpansion
set SCRIPT_DIR=%~dp0

if not exist "%SCRIPT_DIR%esptool.exe" (
    echo ERRO: esptool.exe nao encontrado na pasta!
    pause
    exit /b 1
)

set ESPTOOL_CMD="%SCRIPT_DIR%esptool.exe"

if "%1"=="" (
    set /p COM_PORT="Introduza a porta COM (ex: COM10): "
) else (
    set COM_PORT=%1
)

echo A apagar flash do ESP32...
%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% --baud 921600 erase_flash

if %ERRORLEVEL% EQU 0 (
    echo Flash apagada com sucesso!
) else (
    echo ERRO ao apagar flash!
)

pause
