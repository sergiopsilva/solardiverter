@echo off
setlocal enabledelayedexpansion

cd /d "%~dp0"
set SCRIPT_DIR=%~dp0

echo ============================================================
echo      SolarDiverter PRO v1.2.0-pro - Erase Flash
echo ============================================================
echo.
echo AVISO: Apaga TUDO o que esta no ESP32 (firmware + config + SPIFFS)
echo.

if not exist "%SCRIPT_DIR%esptool.exe" (
    echo ERRO: esptool.exe nao encontrado!
    pause
    exit /b 1
)

if "%1"=="" (
    set /p COM_PORT="Introduza a porta COM (ex: COM4): "
) else (
    set COM_PORT=%1
)
if "!COM_PORT!"=="" set COM_PORT=COM4

echo.
echo A apagar flash em !COM_PORT!...
echo.

"%SCRIPT_DIR%esptool.exe" --chip esp32 --port !COM_PORT! --baud 460800 erase_flash

if %ERRORLEVEL% EQU 0 (
    echo.
    echo Flash apagado com sucesso!
    echo Corra o flash.bat para instalar o firmware.
) else (
    echo.
    echo ERRO ao apagar flash. Verifique a porta COM e a ligacao USB.
)

pause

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
