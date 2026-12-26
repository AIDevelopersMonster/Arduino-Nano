@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"
title KONTAKTS NANO-P01 - TRAFFIC/2 Auto Test

if not exist "%~dp0Run-P01Tests.ps1" (
    echo ERROR: Run-P01Tests.ps1 not found next to this command file.
    if not defined NOPAUSE pause
    exit /b 1
)

where pwsh >nul 2>nul
if not errorlevel 1 goto run_pwsh

where powershell >nul 2>nul
if not errorlevel 1 goto run_winps

echo ERROR: Neither pwsh nor powershell was found in PATH.
if not defined NOPAUSE pause
exit /b 1

:run_pwsh
pwsh -NoProfile -ExecutionPolicy Bypass -File "%~dp0Run-P01Tests.ps1" %*
goto done

:run_winps
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Run-P01Tests.ps1" %*
goto done

:done
set "rc=%errorlevel%"
echo.
if "%rc%"=="0" (
    echo Finished: exit code 0 ^(PASS / no failures^).
) else (
    echo Finished: exit code %rc% ^(check FAIL messages and .log file^).
)
if not defined NOPAUSE pause
exit /b %rc%
