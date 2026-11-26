@echo off
REM ============================================================
REM SolarDiverter PRO v2.0.0 (build 16) - Flash Script para ESP32
REM ============================================================
REM Uso: flash.bat COM_PORT
REM Exemplo: flash.bat COM4
REM
REM Este script faz o flash completo do ESP32 PRO incluindo:
REM   - Erase completo da flash (4MB)
REM   - Bootloader
REM   - Partitions table (OTA support - 2x 1.5MB app partitions)
REM   - Firmware PRO v2.0.0 (build 16 - MQTT em task dedicada + fix backup config OTA)
REM   - SPIFFS PRO (ficheiros web com UI nova)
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
echo      SolarDiverter PRO v2.0.0 (build 16) - ESP32 Flash Tool
echo ============================================================
echo.
echo ATENCAO: Este script vai:
echo   1. Apagar TODA a flash (incluindo configs WiFi)
echo   2. Instalar firmware v2.0.0 (build 16) limpo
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
set "COM_PORT="
if not "%1"=="" (
    set "COM_PORT=%~1"
    REM Aceitar "flash.bat com 4" (dois argumentos) -> COM4
    if not "%2"=="" set "COM_PORT=!COM_PORT!%~2"
)
if "%COM_PORT%"=="" (
    echo Uso: flash.bat COM_PORT
    echo Exemplo: flash.bat COM10
    echo.
    echo Portas COM disponiveis:
    mode
    echo.
    set /p COM_PORT="Introduza a porta COM (ex: COM10): "
)

REM Normalizar porta: remover espacos e converter para maiusculas
set "COM_PORT=!COM_PORT: =!"
for %%a in (aA bB cC dD eE fF gG hH iI jJ kK lL mM nN oO pP qQ rR sS tT uU vV wW xX yY zZ) do (
    for /f "tokens=1,2" %%x in ("%%a") do set "COM_PORT=!COM_PORT:%%x=%%y!"
)

REM Validar formato da porta (deve comecar por COM)
if /i not "%COM_PORT:~0,3%"=="COM" (
    echo ERRO: Porta invalida: "%COM_PORT%"
    echo Use o formato COM_PORT, ex: flash.bat COM4  ou  flash.bat com 4
    pause
    exit /b 1
)

REM Verificar se os ficheiros existem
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

if not exist "%SCRIPT_DIR%firmware_pro.bin" (
    echo ERRO: firmware_pro.bin nao encontrado!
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
echo === VERSAO PRO v2.0.0 (build 16) ===
echo.
echo Ficheiros a enviar:
echo   - bootloader.bin      (0x1000)   - 17 KB
echo   - partitions.bin      (0x8000)   - 3 KB (OTA partitions)
echo   - boot_app0.bin       (0xe000)   - 8 KB
echo   - firmware_pro.bin    (0x10000)  - 1.42 MB (factory app)
echo   - spiffs.bin          (0x310000) - 896 KB
echo.
echo Particoes OTA:
echo   - factory (app0): 0x010000 - 1.5 MB
echo   - ota_0   (app1): 0x190000 - 1.5 MB
echo   - spiffs:         0x310000 - 896 KB
echo.
echo NOTA: Esta versao suporta atualizacoes OTA via Web UI!
echo.
pause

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
echo A fazer flash PRO v2.0.0 (build 16)... Por favor aguarde.
echo ============================================================
echo.

REM Flash completo com todos os componentes PRO (tudo de uma vez)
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
    echo    FLASH PRO v2.0.0 (build 16) CONCLUIDO COM SUCESSO!
    echo ============================================================
    echo.
    echo O dispositivo vai reiniciar automaticamente.
    echo.
    echo Proximos passos:
    echo   1. O dispositivo criou um Access Point WiFi:
    echo      Nome: SolarDiverter-Setup
    echo      Password: solardiverter
    echo.
    echo   2. Conecte-se a esse WiFi
    echo.
    echo   3. Aceda a: http://192.168.4.1
    echo.
    echo   4. Configure a sua rede WiFi no tab "Rede"
    echo.
    echo   5. Verifique a versao no tab "Sistema": deve mostrar v2.0.0 (build 16)
    echo.
    echo   6. Para updates futuros, use OTA via Web UI!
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
