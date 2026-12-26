@echo off
setlocal EnableExtensions
chcp 65001 >nul
cd /d "%~dp0"
title KONTAKTS NANO-P01 - Build C# TrafficControl.exe

set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%CSC%" set "CSC=%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe"
if not exist "%CSC%" (
    echo [ERROR] .NET Framework csc.exe not found.
    echo         Use Start-TrafficControl.cmd or build TrafficControl.csproj with dotnet SDK.
    pause
    exit /b 1
)

if not exist "dist" mkdir "dist"
echo Building dist\TrafficControl.exe with %CSC% ...
"%CSC%" /nologo /target:winexe /optimize+ /utf8output ^
    /out:"dist\TrafficControl.exe" ^
    /r:System.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll ^
    TrafficControl.cs Program.cs
if errorlevel 1 (
    echo [ERROR] C# compilation failed.
    pause
    exit /b 1
)

echo.
echo [OK] Standalone EXE created: %CD%\dist\TrafficControl.exe
echo      (No external DLLs required on Windows 10/11.)
pause
exit /b 0
