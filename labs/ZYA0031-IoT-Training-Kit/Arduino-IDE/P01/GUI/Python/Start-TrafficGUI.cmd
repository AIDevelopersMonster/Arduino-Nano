@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"
title KONTAKTS NANO-P01 - Python GUI
where python >nul 2>nul
if not errorlevel 1 (
    python "%~dp0traffic_gui.py"
    goto done
)
where py >nul 2>nul
if not errorlevel 1 (
    py -3 "%~dp0traffic_gui.py"
    goto done
)
echo ERROR: Python 3 not found in PATH.
pause
exit /b 1
:done
if errorlevel 1 pause
