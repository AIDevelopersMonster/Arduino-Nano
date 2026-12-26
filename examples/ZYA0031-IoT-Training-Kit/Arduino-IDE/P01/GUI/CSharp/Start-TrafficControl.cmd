@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"
title KONTAKTS NANO-P01 - C# WinForms GUI
powershell.exe -STA -NoProfile -ExecutionPolicy Bypass -File "%~dp0Start-TrafficControl.ps1" %*
if errorlevel 1 pause
