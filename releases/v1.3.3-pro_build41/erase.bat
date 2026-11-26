@echo off
REM ============================================================
REM SolarDiverter PRO v1.3.3 - Erase Flash
REM ============================================================
REM Uso: erase.bat COM_PORT
REM Exemplo: erase.bat COM10
REM ============================================================

setlocal enabledelayedexpansion

REM Obter diretorio do script
set SCRIPT_DIR=%~dp0

echo ============================================================
echo      SolarDiverter PRO - ESP32 Erase Tool
echo ============================================================
echo.
echo ATENCAO: Este script vai APAGAR TODA a flash do ESP32!
echo Todas as configuracoes serao perdidas.
echo.

if not exist "%SCRIPT_DIR%esptool.exe" (
    echo ERRO: esptool.exe nao encontrado!
    pause
    exit /b 1
)

set ESPTOOL_CMD="%SCRIPT_DIR%esptool.exe"

if "%1"=="" (
    set /p COM_PORT="Introduza a porta COM (ex: COM10): "
) else (
    set COM_PORT=%1
)

echo.
echo Porta: %COM_PORT%
echo A apagar flash...
%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% erase_flash
if %ERRORLEVEL% EQU 0 (
    echo Flash apagada com sucesso!
) else (
    echo ERRO ao apagar flash!
)
pause
