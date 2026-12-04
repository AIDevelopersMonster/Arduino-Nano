@echo off
setlocal
cd /d "%~dp0"
title KONTAKTS AVR-11B - WebUSB Separate
where python >nul 2>nul
if errorlevel 1 goto use_py
python -c "import sys; sys.exit(0 if sys.version_info >= (3, 8) else 1)" >nul 2>nul
if errorlevel 1 goto use_py
python "%~dp0start_avr11b.py" --separate
goto done
:use_py
where py >nul 2>nul
if errorlevel 1 goto no_python
py -3 -c "import sys; sys.exit(0 if sys.version_info >= (3, 8) else 1)" >nul 2>nul
if errorlevel 1 goto no_python
py -3 "%~dp0start_avr11b.py" --separate
goto done
:no_python
echo Python 3.8 or newer is required. Install from https://www.python.org/
pause
exit /b 1
:done
set "rc=%errorlevel%"
if not "%rc%"=="0" pause
exit /b %rc%
