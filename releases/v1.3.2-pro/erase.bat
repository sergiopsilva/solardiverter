@echo off
REM ============================================================
REM SolarDiverter PRO v1.3.0-OTA - Erase Flash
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

REM === Verificar esptool.exe local ===
if not exist "%SCRIPT_DIR%esptool.exe" (
    echo ERRO: esptool.exe nao encontrado na pasta!
    echo O ficheiro esptool.exe deve estar junto com este script.
    pause
    exit /b 1
)

set ESPTOOL_CMD="%SCRIPT_DIR%esptool.exe"
echo A usar esptool.exe local...
echo.

REM Verificar porta COM
if "%1"=="" (
    echo Uso: erase.bat COM_PORT
    echo Exemplo: erase.bat COM10
    echo.
    echo Portas COM disponiveis:
    mode
    echo.
    set /p COM_PORT="Introduza a porta COM (ex: COM10): "
) else (
    set COM_PORT=%1
)

echo.
echo Porta: %COM_PORT%
echo.
set /p CONFIRM="Tem a certeza que deseja APAGAR TUDO? (S/N): "

if /i not "%CONFIRM%"=="S" (
    echo Operacao cancelada.
    pause
    exit /b 0
)

echo.
echo ============================================================
echo A apagar flash... Por favor aguarde.
echo ============================================================
echo.

%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% --baud 921600 erase_flash

if %ERRORLEVEL% EQU 0 (
    echo.
    echo ============================================================
    echo    FLASH APAGADO COM SUCESSO!
    echo ============================================================
    echo.
    echo Use flash.bat para reinstalar o firmware.
    echo.
) else (
    echo.
    echo ============================================================
    echo    ERRO AO APAGAR!
    echo ============================================================
    echo.
    echo Verifique:
    echo   - A porta COM esta correcta?
    echo   - O cabo USB esta bem ligado?
    echo.
)

pause
