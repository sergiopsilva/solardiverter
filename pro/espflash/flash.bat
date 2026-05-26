@echo off
REM ============================================================
REM SolarDiverter PRO - Flash Script para ESP32
REM ============================================================
REM Uso: flash.bat COM_PORT
REM Exemplo: flash.bat COM10
REM
REM Este script faz o flash completo do ESP32 PRO incluindo:
REM   - Bootloader
REM   - Partitions table (huge_app - 3MB app, no OTA)
REM   - Firmware PRO
REM   - SPIFFS (ficheiros web)
REM
REM Requisitos: Nenhum! Todos os ficheiros necessarios estao
REM             incluidos nesta pasta (esptool.exe)
REM ============================================================

setlocal enabledelayedexpansion

REM Obter diretorio do script
set SCRIPT_DIR=%~dp0

echo ============================================================
echo      SolarDiverter PRO - ESP32 Flash Tool
echo      (Extended Features - No OTA)
echo ============================================================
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

REM === Verificar porta COM ===
if "%~1"=="" (
    echo.
    echo Portas COM disponiveis:
    for /f "tokens=1" %%a in ('mode ^| findstr "COM"') do echo   %%a
    echo.
    set /p COM_PORT="Introduza a porta COM (ex: COM10): "
) else (
    set COM_PORT=%~1
)

REM Verificar se porta foi especificada
if "%COM_PORT%"=="" (
    echo ERRO: Porta COM nao especificada!
    pause
    exit /b 1
)

REM === Verificar ficheiros ===
if not exist "%SCRIPT_DIR%firmware_pro.bin" (
    echo ERRO: firmware_pro.bin nao encontrado!
    pause
    exit /b 1
)

if not exist "%SCRIPT_DIR%bootloader.bin" (
    echo ERRO: bootloader.bin nao encontrado!
    pause
    exit /b 1
)

if not exist "%SCRIPT_DIR%partitions.bin" (
    echo ERRO: partitions.bin nao encontrado!
    pause
    exit /b 1
)

if not exist "%SCRIPT_DIR%spiffs.bin" (
    echo ERRO: spiffs.bin nao encontrado!
    pause
    exit /b 1
)

if not exist "%SCRIPT_DIR%boot_app0.bin" (
    echo ERRO: boot_app0.bin nao encontrado!
    pause
    exit /b 1
)

echo.
echo Porta: %COM_PORT%
echo.
echo Ficheiros a enviar:
echo   - bootloader.bin      (0x1000)
echo   - partitions.bin      (0x8000)
echo   - boot_app0.bin       (0xe000)
echo   - firmware_pro.bin    (0x10000)
echo   - spiffs.bin          (0x310000)
echo.
echo NOTA: Versao PRO sem OTA - 3MB para firmware
echo.

echo.
echo ============================================================
echo A apagar flash... Por favor aguarde.
echo ============================================================
echo.

REM Apagar flash completo antes de escrever
%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% --baud 921600 erase_flash

if %ERRORLEVEL% NEQ 0 (
    echo.
    echo ERRO ao apagar flash! Verifique a conexao.
    pause
    exit /b 1
)

echo.
echo ============================================================
echo A fazer flash... Por favor aguarde.
echo ============================================================
echo.

REM Flash PRO (huge_app partition - SPIFFS em 0x310000)
%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% --baud 921600 ^
    write_flash -z --flash_mode dio --flash_freq 40m --flash_size 4MB ^
    0x1000 "%SCRIPT_DIR%bootloader.bin" ^
    0x8000 "%SCRIPT_DIR%partitions.bin" ^
    0xe000 "%SCRIPT_DIR%boot_app0.bin" ^
    0x10000 "%SCRIPT_DIR%firmware_pro.bin" ^
    0x310000 "%SCRIPT_DIR%spiffs.bin"

if %ERRORLEVEL% EQU 0 (
    echo.
    echo ============================================================
    echo    FLASH PRO CONCLUIDO COM SUCESSO!
    echo ============================================================
    echo.
    echo Firmware + SPIFFS carregados com sucesso!
    echo O dispositivo vai reiniciar automaticamente.
    echo Aceda a http://192.168.4.1 para configurar o WiFi.
    echo.
) else (
    echo.
    echo ============================================================
    echo    ERRO NO FLASH!
    echo ============================================================
    echo.
    echo Verifique:
    echo   - A porta COM esta correcta?
    echo   - O cabo USB esta bem ligado?
    echo   - O driver do ESP32 esta instalado?
    echo.
)

pause
