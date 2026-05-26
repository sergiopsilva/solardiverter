@echo off
REM ============================================================
REM SolarDiverter PRO - Erase Flash ESP32
REM ============================================================
REM Uso: erase.bat COM_PORT
REM Exemplo: erase.bat COM10
REM
REM Este script apaga completamente a flash do ESP32.
REM ATENCAO: Todos os dados serao perdidos!
REM
REM Requisitos: Nenhum! Todos os ficheiros necessarios estao
REM             incluidos nesta pasta (esptool.exe)
REM ============================================================

setlocal enabledelayedexpansion

REM Obter diretorio do script
set SCRIPT_DIR=%~dp0

echo ============================================================
echo      SolarDiverter PRO - ESP32 Erase Tool
echo ============================================================
echo.
echo ATENCAO: Este comando apaga TODOS os dados do ESP32!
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

if "%COM_PORT%"=="" (
    echo ERRO: Porta COM nao especificada!
    pause
    exit /b 1
)

echo.
echo Porta: %COM_PORT%
echo.
echo AVISO: Todos os dados serao apagados permanentemente!
echo.

echo.
echo ============================================================
echo A apagar flash... Por favor aguarde.
echo ============================================================
echo.

%ESPTOOL_CMD% --chip esp32 --port %COM_PORT% erase_flash

if %ERRORLEVEL% EQU 0 (
    echo.
    echo ============================================================
    echo    FLASH APAGADA COM SUCESSO!
    echo ============================================================
    echo.
    echo Pode agora fazer flash do firmware novo com flash.bat
    echo.
) else (
    echo.
    echo ============================================================
    echo    ERRO AO APAGAR!
    echo ============================================================
    echo.
    echo Verifique a ligacao e tente novamente.
    echo.
)

pause
