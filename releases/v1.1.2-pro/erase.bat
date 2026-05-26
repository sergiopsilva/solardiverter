@echo off
echo ========================================
echo   Solar Diverter v1.1.2-pro Erase
echo ========================================
echo.

set /p port="Digite a porta COM (exemplo: COM4): "
if "%port%"=="" set port=COM4

echo.
echo Apagando flash completo...
esptool.exe --chip esp32 --port %port% --baud 460800 --before default_reset --after hard_reset erase_flash

echo.
echo ========================================
echo   Flash apagado com sucesso!
echo ========================================
pause
REM ============================================================
REM SolarDiverter PRO - Erase Flash
REM ============================================================
REM Uso: erase.bat COM_PORT
REM Exemplo: erase.bat COM10
REM ============================================================

setlocal enabledelayedexpansion

REM Obter diretorio do script
set SCRIPT_DIR=%~dp0

echo ============================================================
echo      SolarDiverter - ESP32 Erase Tool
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
    set /p COM_PORT="Introduza a porta COM (ex: COM10): "
) else (
    set COM_PORT=%1
)

echo.
echo.
echo A apagar flash... Por favor aguarde.
echo.

%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% erase_flash

if %ERRORLEVEL% EQU 0 (
    echo.
    echo ============================================================
    echo    FLASH APAGADA COM SUCESSO!
    echo ============================================================
    echo.
    echo Execute flash.bat para reinstalar o firmware.
    echo.
) else (
    echo.
    echo ============================================================
    echo    ERRO AO APAGAR!
    echo ============================================================
    echo.
)

pause
