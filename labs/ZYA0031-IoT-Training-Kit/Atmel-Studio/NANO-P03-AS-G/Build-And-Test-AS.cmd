@echo off
setlocal EnableExtensions
chcp 65001 >nul
cd /d "%~dp0"
title KONTAKTS NANO-P03-AS-G v0.1 - Build, Flash & Test (Atmel Studio Bare-Metal)

where pwsh >nul 2>nul
if not errorlevel 1 (
    pwsh -NoProfile -ExecutionPolicy Bypass -File "%~dp0Build-And-Test-AS.ps1" %*
    goto :done
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Build-And-Test-AS.ps1" %*

:done
set "RC=%ERRORLEVEL%"
echo.
if not "%RC%"=="0" echo [ERROR] Build/Test exited with code %RC%.
pause
exit /b %RC%
