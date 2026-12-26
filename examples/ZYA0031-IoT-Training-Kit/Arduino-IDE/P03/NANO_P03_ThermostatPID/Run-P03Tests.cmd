@echo off
setlocal EnableExtensions
chcp 65001 >nul
cd /d "%~dp0"
title KONTAKTS NANO-P03 - Automated Test (THERM/1)

where pwsh >nul 2>nul
if not errorlevel 1 (
    pwsh -NoProfile -ExecutionPolicy Bypass -File "%~dp0Run-P03Tests.ps1" %*
    goto :done
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Run-P03Tests.ps1" %*

:done
set "RC=%ERRORLEVEL%"
echo.
if not "%RC%"=="0" echo [ERROR] Test runner exited with code %RC%.
pause
exit /b %RC%
