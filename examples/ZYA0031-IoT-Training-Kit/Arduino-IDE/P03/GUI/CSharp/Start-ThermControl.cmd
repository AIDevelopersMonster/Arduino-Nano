@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"
powershell.exe -STA -NoProfile -ExecutionPolicy Bypass -File "%~dp0Start-ThermControl.ps1" %*
if errorlevel 1 pause
