@echo off
setlocal enabledelayedexpansion

REM Mudar para a pasta do script (resolve paths relativos)
cd /d "%~dp0"
set SCRIPT_DIR=%~dp0

echo ============================================================
echo      SolarDiverter PRO v1.1.3-pro - Flash Tool
echo ============================================================
echo.

REM === Verificar ficheiros necessarios ===
if not exist "%SCRIPT_DIR%esptool.exe" (
    echo ERRO: esptool.exe nao encontrado!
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

REM === Porta COM ===
if "%1"=="" (
    echo Portas COM disponiveis:
    mode | findstr "COM"
    echo.
    set /p COM_PORT="Introduza a porta COM (ex: COM4): "
) else (
    set COM_PORT=%1
)
if "!COM_PORT!"=="" set COM_PORT=COM4

echo.
echo Porta: !COM_PORT!
echo.
echo Ficheiros a enviar:
echo   bootloader.bin   ^> 0x1000
echo   partitions.bin   ^> 0x8000
echo   boot_app0.bin    ^> 0xE000
echo   firmware_pro.bin ^> 0x10000
echo   spiffs.bin       ^> 0x310000
echo.

echo ============================================================
echo  Passo 1/2: A apagar flash... Aguarde.
echo ============================================================
echo.

"%SCRIPT_DIR%esptool.exe" --chip esp32 --port !COM_PORT! --baud 460800 erase_flash

if %ERRORLEVEL% NEQ 0 (
    echo.
    echo ERRO ao apagar flash!
    echo Verifique: cabo USB, porta COM correcta, driver CH340/CP210x instalado.
    pause
    exit /b 1
)

echo.
echo ============================================================
echo  Passo 2/2: A gravar firmware PRO... Aguarde.
echo ============================================================
echo.

"%SCRIPT_DIR%esptool.exe" --chip esp32 --port !COM_PORT! --baud 460800 ^
    write_flash -z --flash_mode dio --flash_freq 40m --flash_size 4MB ^
    0x1000  "%SCRIPT_DIR%bootloader.bin" ^
    0x8000  "%SCRIPT_DIR%partitions.bin" ^
    0xe000  "%SCRIPT_DIR%boot_app0.bin" ^
    0x10000 "%SCRIPT_DIR%firmware_pro.bin" ^
    0x310000 "%SCRIPT_DIR%spiffs.bin"

if %ERRORLEVEL% EQU 0 (
    echo.
    echo ============================================================
    echo    FLASH PRO CONCLUIDO COM SUCESSO!
    echo ============================================================
    echo.
    echo O dispositivo vai reiniciar automaticamente.
    echo Ligue-se ao WiFi "SolarDiverter-Setup" para configurar.
    echo Ou aceda a http://192.168.4.1 se ja estiver configurado.
    echo.
    echo IMPORTANTE: Ative a licenca PRO na interface web.
    echo.
) else (
    echo.
    echo ============================================================
    echo    ERRO NO FLASH!
    echo ============================================================
    echo.
    echo Verifique:
    echo   1. Porta COM correcta? (actualmente: !COM_PORT!)
    echo   2. Cabo USB bem ligado?
    echo   3. Driver CH340 ou CP210x instalado?
    echo   4. Tente baud 115200: edite este ficheiro e mude 460800 para 115200
    echo.
)

pause
