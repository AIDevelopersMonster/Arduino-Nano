@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"
title KONTAKTS NANO-P02 - C# WinForms NIGHT/1 GUI
powershell.exe -STA -NoProfile -ExecutionPolicy Bypass -File "%~dp0Start-NightControl.ps1" %*
if errorlevel 1 pause
