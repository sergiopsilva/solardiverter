@echo off
REM ============================================================
REM SolarDiverter LITE v1.1.2 - Flash Script para ESP32
REM ============================================================
REM Uso: flash.bat COM_PORT
REM Exemplo: flash.bat COM4
REM
REM Este script faz o flash completo do ESP32 LITE incluindo:
REM   - Erase completo da flash (4MB)
REM   - Bootloader
REM   - Partitions table
REM   - Firmware LITE v1.1.2
REM   - SPIFFS LITE (ficheiros web)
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
echo      SolarDiverter LITE v1.1.2 - ESP32 Flash Tool
echo ============================================================
echo.
echo ATENCAO: Este script vai:
echo   1. Apagar TODA a flash (incluindo configs WiFi)
echo   2. Instalar firmware v1.1.2 limpo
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

REM === Verificar porta COM ===
if "%1"=="" (
    echo Uso: flash.bat COM_PORT
    echo Exemplo: flash.bat COM4
    echo.
    echo Portas COM disponiveis:
    mode
    echo.
    set /p COM_PORT="Introduza a porta COM (ex: COM4): "
) else (
    set COM_PORT=%1
)

REM === Verificar se os ficheiros existem ===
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

if not exist "%SCRIPT_DIR%boot_app0.bin" (
    echo ERRO: boot_app0.bin nao encontrado!
    pause
    exit /b 1
)

if not exist "%SCRIPT_DIR%firmware_lite.bin" (
    echo ERRO: firmware_lite.bin nao encontrado!
    pause
    exit /b 1
)

if not exist "%SCRIPT_DIR%spiffs.bin" (
    echo ERRO: spiffs.bin nao encontrado!
    pause
    exit /b 1
)

echo.
echo Porta: %COM_PORT%
echo.
echo === VERSAO LITE v1.1.2 ===
echo.
echo Ficheiros a enviar:
echo   - bootloader.bin      (0x1000)
echo   - partitions.bin      (0x8000)
echo   - boot_app0.bin       (0xe000)
echo   - firmware_lite.bin   (0x10000)
echo   - spiffs.bin          (0x310000)
echo.
pause

echo.
echo ============================================================
echo A apagar flash... Por favor aguarde.
echo ============================================================
echo.

%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% --baud 921600 erase_flash

if %ERRORLEVEL% NEQ 0 (
    echo.
    echo ERRO ao apagar flash! Verifique a conexao e a porta COM.
    pause
    exit /b 1
)

echo.
echo ============================================================
echo A fazer flash LITE v1.1.2... Por favor aguarde.
echo ============================================================
echo.

%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% --baud 460800 ^
    write_flash -z --flash_mode dio --flash_freq 40m --flash_size 4MB ^
    0x1000 "%SCRIPT_DIR%bootloader.bin" ^
    0x8000 "%SCRIPT_DIR%partitions.bin" ^
    0xe000 "%SCRIPT_DIR%boot_app0.bin" ^
    0x10000 "%SCRIPT_DIR%firmware_lite.bin" ^
    0x290000 "%SCRIPT_DIR%spiffs.bin"

if %ERRORLEVEL% EQU 0 (
    echo.
    echo ============================================================
    echo    FLASH LITE v1.1.2 CONCLUIDO COM SUCESSO!
    echo ============================================================
    echo.
    echo O dispositivo vai reiniciar automaticamente.
    echo.
    echo Proximos passos:
    echo   1. O dispositivo criou um Access Point WiFi:
    echo      Nome: SolarDiverter-XXXXXX
    echo      Password: 12345678
    echo.
    echo   2. Conecte-se a esse WiFi
    echo.
    echo   3. Aceda a: http://192.168.4.1
    echo.
) else (
    echo.
    echo ============================================================
    echo    ERRO NO FLASH! Verifique a conexao e tente novamente.
    echo ============================================================
    echo.
)

pause