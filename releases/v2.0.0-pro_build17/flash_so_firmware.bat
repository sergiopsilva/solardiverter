@echo off
REM ============================================================
REM SolarDiverter PRO - Atualizar SO O FIRMWARE (SEM APAGAR A CONFIG)
REM ============================================================
REM Uso: flash_so_firmware.bat COM_PORT
REM Exemplo: flash_so_firmware.bat COM4
REM
REM PARA QUEM JA TEM O FIRMWARE 1.3.3-pro (ou 2.0.0) INSTALADO
REM E QUER ATUALIZAR PARA A build 16 SEM PERDER NADA:
REM
REM   - NAO apaga a flash
REM   - NAO toca no SPIFFS (Web UI) nem no NVS (config/WiFi)
REM   - Grava o firmware novo nas DUAS particoes de app (0x10000 e 0x190000)
REM     para garantir que arranca a build nova independentemente da
REM     particao ativa (ota_0/ota_1)
REM
REM Depois do flash, o dispositivo arranca com a MESMA config
REM (WiFi, fontes, canais, MQTT...).
REM
REM ATENCAO: desligue/ligue o dispositivo por USB (modo download)
REM ou use o botao BOOT se o esptool nao conseguir ligar.
REM ============================================================

setlocal enabledelayedexpansion

set SCRIPT_DIR=%~dp0

if not exist "%SCRIPT_DIR%esptool.exe" (
    echo ERRO: esptool.exe nao encontrado nesta pasta!
    pause
    exit /b 1
)
if not exist "%SCRIPT_DIR%firmware_pro.bin" (
    echo ERRO: firmware_pro.bin nao encontrado nesta pasta!
    pause
    exit /b 1
)

set "COM_PORT="
if not "%1"=="" (
    set "COM_PORT=%~1"
    if not "%2"=="" set "COM_PORT=!COM_PORT!%~2"
)
if "%COM_PORT%"=="" (
    echo Uso: flash_so_firmware.bat COM_PORT
    echo Exemplo: flash_so_firmware.bat COM4
    echo.
    set /p COM_PORT="Introduza a porta COM (ex: COM4): "
)
set "COM_PORT=!COM_PORT: =!"
for %%a in (aA bB cC dD eE fF gG hH iI jJ kK lL mM nN oO pP qQ rR sS tT uU vV wW xX yY zZ) do (
    for /f "tokens=1,2" %%x in ("%%a") do set "COM_PORT=!COM_PORT:%%x=%%y!"
)

echo ============================================================
echo    Atualizar SO FIRMWARE para v2.0.0 (build 16) - porta %COM_PORT%
echo    (config e Web UI sao PRESERVADAS - sem erase)
echo ============================================================
echo.

"%SCRIPT_DIR%esptool.exe" --chip esp32 --port %COM_PORT% --baud 921600 ^
    write_flash -z --flash_mode dio --flash_freq 40m --flash_size 4MB ^
    0x10000 "%SCRIPT_DIR%firmware_pro.bin" ^
    0x190000 "%SCRIPT_DIR%firmware_pro.bin"

if %ERRORLEVEL% EQU 0 (
    echo.
    echo ============================================================
    echo    FIRMWARE ATUALIZADO COM SUCESSO!
    echo ============================================================
    echo.
    echo O dispositivo vai reiniciar com a MESMA config.
    echo Aguarde ~30-60 s e verifique no tab "Sistema": v2.0.0 (build 16).
    echo.
) else (
    echo.
    echo ERRO NO FLASH! Verifique:
    echo   - Cabo USB (dados, nao so alimentacao)
    echo   - Porta COM correcta
    echo   - Driver CP210x/CH340 instalado
    echo   - Botao BOOT pressionado ao ligar
    echo.
)

pause
