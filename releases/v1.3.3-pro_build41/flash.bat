@echo off
REM ============================================================
REM SolarDiverter PRO v1.3.3 - Flash Script para ESP32
REM ============================================================
REM Uso: flash.bat COM_PORT
REM Exemplo: flash.bat COM4
REM
REM Este script faz o flash completo do ESP32 PRO incluindo:
REM   - Erase completo da flash (4MB)
REM   - Bootloader
REM   - Partitions table (OTA support - 2x 1.5MB app partitions)
REM   - Firmware PRO v1.3.3 (build 41)
REM   - SPIFFS PRO (ficheiros web)
REM
REM NOTA: Este script apaga TUDO (incluindo configs WiFi)
REM       O dispositivo vai iniciar em modo AP como primeira vez
REM
REM Requisitos: Nenhum! Todos os ficheiros necessarios estao
REM             incluidos nesta pasta (esptool.exe)
REM ============================================================

setlocal enabledelayedexpansion

REM Obter diretorio do script
set SCRIPT_DIR=%~dp0

echo ============================================================
echo      SolarDiverter PRO v1.3.3 - ESP32 Flash Tool
echo ============================================================
echo.
echo ATENCAO: Este script vai:
echo   1. Apagar TODA a flash (incluindo configs WiFi)
echo   2. Instalar firmware v1.3.3 limpo
echo   3. Dispositivo vai iniciar em modo AP (primeira vez)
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
    echo Uso: flash.bat COM_PORT
    echo Exemplo: flash.bat COM10
    echo.
    echo Portas COM disponiveis:
    mode
    echo.
    set /p COM_PORT="Introduza a porta COM (ex: COM10): "
) else (
    set COM_PORT=%1
)

echo.
echo Porta selecionada: %COM_PORT%
echo.

REM === 1. Erase Complete Flash (4MB) ===
echo [1/4] A apagar flash (4MB - pode demorar 10-30s)...
%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% erase_flash
if %ERRORLEVEL% NEQ 0 (
    echo ERRO: Falha ao apagar flash!
    echo Verifique se o ESP32 esta ligado e a porta %COM_PORT% esta correta.
    pause
    exit /b 1
)
echo OK - Flash apagada.
echo.

REM === 2. Bootloader + Partition Table ===
echo [2/4] A escrever bootloader e tabela de particoes...
%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% --baud 921600 ^
  write_flash -z --flash_mode dio --flash_freq 40m --flash_size detect ^
  0x1000 "%SCRIPT_DIR%bootloader.bin" ^
  0x8000 "%SCRIPT_DIR%partitions.bin" ^
  0xe000 "%SCRIPT_DIR%boot_app0.bin"
if %ERRORLEVEL% NEQ 0 (
    echo ERRO: Falha ao escrever bootloader!
    pause
    exit /b 1
)
echo OK.
echo.

REM === 3. Firmware PRO ===
echo [3/4] A escrever firmware PRO v1.3.3 (build 41)...
%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% --baud 921600 ^
  write_flash -z --flash_mode dio --flash_freq 40m --flash_size detect ^
  0x10000 "%SCRIPT_DIR%firmware_pro.bin"
if %ERRORLEVEL% NEQ 0 (
    echo ERRO: Falha ao escrever firmware!
    pause
    exit /b 1
)
echo OK.
echo.

REM === 4. SPIFFS (Web UI files) ===
echo [4/4] A escrever ficheiros web (SPIFFS)...
%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% --baud 921600 ^
  write_flash -z --flash_mode dio --flash_freq 40m --flash_size detect ^
  0x310000 "%SCRIPT_DIR%spiffs.bin"
if %ERRORLEVEL% NEQ 0 (
    echo ERRO: Falha ao escrever SPIFFS!
    pause
    exit /b 1
)
echo OK.
echo.

echo ============================================================
echo      FLASH COMPLETO COM SUCESSO!
echo ============================================================
echo.
echo O ESP32 vai reiniciar. Primeiro arranque:
echo   - WiFi AP: "SolarDiverter-Setup"
echo   - Aceder: http://192.168.4.1
echo   - Configurar WiFi no separador Setup
echo.
echo Build 41 - Corrigido: aproveitar excedente solar quando
echo            temp. maxima atingida (use_auto_on_tmax).
echo ============================================================
echo.
pause
