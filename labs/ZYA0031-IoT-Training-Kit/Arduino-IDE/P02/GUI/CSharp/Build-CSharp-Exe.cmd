@echo off
setlocal EnableExtensions
chcp 65001 >nul
cd /d "%~dp0"
title KONTAKTS NANO-P02 - Build C# NightControl.exe

set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%CSC%" set "CSC=%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe"
if not exist "%CSC%" ( echo [ERROR] csc.exe not found. & pause & exit /b 1 )

if not exist "dist" mkdir "dist"
"%CSC%" /nologo /target:winexe /optimize+ /utf8output /out:"dist\NightControl.exe" ^
    /r:System.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll NightControl.cs Program.cs
if errorlevel 1 ( pause & exit /b 1 )
echo [OK] Created: %CD%\dist\NightControl.exe
pause
