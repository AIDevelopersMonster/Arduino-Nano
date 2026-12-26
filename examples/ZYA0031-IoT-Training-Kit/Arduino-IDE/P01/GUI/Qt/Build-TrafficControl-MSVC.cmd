@echo off
setlocal EnableExtensions
chcp 65001 >nul
cd /d "%~dp0"
title KONTAKTS NANO-P01 - Build Qt TrafficControl (MSVC x64)

set "PROJ_DIR=%~dp0"
if "%PROJ_DIR:~-1%"=="\" set "PROJ_DIR=%PROJ_DIR:~0,-1%"

if not "%~1"=="" set "QT_DIR=%~1"
if not defined QT_DIR set "QT_DIR=%USERPROFILE%\Qt\6.8.3\msvc2022_64"

echo ============================================================
echo  KONTAKTS ^| NANO-P01 TRAFFIC/2 - C++/Qt Build (MSVC x64)
echo ============================================================
echo  Project : %PROJ_DIR%
echo  QtDir   : %QT_DIR%
echo.

if not exist "%PROJ_DIR%\CMakeLists.txt" (
    echo [ERROR] CMakeLists.txt not found in: %PROJ_DIR%
    pause
    exit /b 1
)

if not exist "%QT_DIR%\bin\windeployqt.exe" (
    echo [ERROR] Qt kit not found at: %QT_DIR%
    echo         Set QT_DIR env var or pass path as argument:
    echo         Build-TrafficControl-MSVC.cmd "C:\Qt\6.x.x\msvc2022_64"
    pause
    exit /b 1
)

if defined VCToolsRedistDir (
    echo [1/4] VS 2022 x64 environment already active.
    goto :env_ready
)

set "VCVARS="
if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"

if defined VCVARS goto :init_vs

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto :vs_missing
for /f "usebackq delims=" %%I in (`""%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do (
    if exist "%%I\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
)

if not defined VCVARS goto :vs_missing

:init_vs
echo [1/4] Initializing VS 2022 x64 environment...
echo       %VCVARS%
call "%VCVARS%" >nul
if errorlevel 1 (
    echo [ERROR] Failed to initialize vcvars64.bat
    pause
    exit /b 1
)
cd /d "%PROJ_DIR%"
goto :env_ready

:vs_missing
echo [ERROR] Visual Studio 2022 vcvars64.bat not found.
pause
exit /b 1

:env_ready
where cmake >nul 2>nul
if errorlevel 1 (
    echo [ERROR] cmake not found in PATH. Install CMake or VS C++ CMake tools.
    pause
    exit /b 1
)

echo.
echo [2/4] CMake configure...
cmake -S "%PROJ_DIR%" -B "%PROJ_DIR%\build-msvc" -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="%QT_DIR%"
if errorlevel 1 (
    echo [ERROR] CMake configure failed.
    pause
    exit /b 1
)

echo.
echo [3/4] CMake build (Release)...
cmake --build "%PROJ_DIR%\build-msvc" --config Release
if errorlevel 1 (
    echo [ERROR] Build failed.
    pause
    exit /b 1
)

echo.
echo [4/4] CTest (protocol_test)...
ctest --test-dir "%PROJ_DIR%\build-msvc" -C Release --output-on-failure
if errorlevel 1 (
    echo [ERROR] CTest failed.
    pause
    exit /b 1
)

echo.
if exist "%PROJ_DIR%\Package-TrafficControl.ps1" goto :run_package

echo [DEPLOY] Package-TrafficControl.ps1 not found, deploying Qt DLLs into build-msvc\Release...
set "PATH=%QT_DIR%\bin;%PATH%"
"%QT_DIR%\bin\windeployqt.exe" --release --no-translations "%PROJ_DIR%\build-msvc\Release\TrafficControl.exe"
if errorlevel 1 (
    echo [ERROR] windeployqt failed.
    pause
    exit /b 1
)
echo [OK] Runnable EXE: %PROJ_DIR%\build-msvc\Release\TrafficControl.exe
goto :done

:run_package
echo [PACK] Running Package-TrafficControl.ps1...
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%PROJ_DIR%\Package-TrafficControl.ps1" -QtDir "%QT_DIR%"
if errorlevel 1 (
    echo [ERROR] Packaging failed.
    pause
    exit /b 1
)

:done
echo.
echo ============================================================
echo  BUILD + TEST + DEPLOY COMPLETE
echo ============================================================
pause
exit /b 0
