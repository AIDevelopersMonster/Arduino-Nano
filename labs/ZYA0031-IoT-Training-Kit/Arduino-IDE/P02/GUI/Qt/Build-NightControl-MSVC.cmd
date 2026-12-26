@echo off
setlocal EnableExtensions
chcp 65001 >nul
cd /d "%~dp0"
title KONTAKTS NANO-P02 - Build Qt NightControl (MSVC x64)

set "PROJ_DIR=%~dp0"
if "%PROJ_DIR:~-1%"=="\" set "PROJ_DIR=%PROJ_DIR:~0,-1%"

if not "%~1"=="" set "QT_DIR=%~1"
if not defined QT_DIR set "QT_DIR=%USERPROFILE%\Qt\6.8.3\msvc2022_64"

echo ============================================================
echo  KONTAKTS ^| NANO-P02 NIGHT/1 - C++/Qt Build (MSVC x64)
echo ============================================================
echo  Project : %PROJ_DIR%
echo  QtDir   : %QT_DIR%
echo.

if not exist "%QT_DIR%\bin\windeployqt.exe" (
    echo [ERROR] Qt kit not found at: %QT_DIR%
    pause
    exit /b 1
)

if defined VCToolsRedistDir goto :env_ready
set "VCVARS="
if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if defined VCVARS goto :init_vs

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq delims=" %%I in (`""%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do (
        if exist "%%I\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
    )
)
if not defined VCVARS (
    echo [ERROR] Visual Studio 2022 vcvars64.bat not found.
    pause
    exit /b 1
)

:init_vs
echo [1/4] Initializing VS 2022 x64: %VCVARS%
call "%VCVARS%" >nul
if errorlevel 1 ( pause & exit /b 1 )
cd /d "%PROJ_DIR%"

:env_ready
cmake -S "%PROJ_DIR%" -B "%PROJ_DIR%\build-msvc" -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="%QT_DIR%"
if errorlevel 1 ( pause & exit /b 1 )
cmake --build "%PROJ_DIR%\build-msvc" --config Release
if errorlevel 1 ( pause & exit /b 1 )
ctest --test-dir "%PROJ_DIR%\build-msvc" -C Release --output-on-failure
if errorlevel 1 ( pause & exit /b 1 )

if exist "%PROJ_DIR%\Package-NightControl.ps1" (
    powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%PROJ_DIR%\Package-NightControl.ps1" -QtDir "%QT_DIR%"
    if errorlevel 1 ( pause & exit /b 1 )
)
echo.
echo BUILD + TEST + PACKAGE COMPLETE
pause
exit /b 0
