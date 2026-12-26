@echo off
setlocal EnableExtensions
chcp 65001 >nul
cd /d "%~dp0"
set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%CSC%" set "CSC=%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe"
if not exist "dist" mkdir "dist"
"%CSC%" /nologo /target:winexe /optimize+ /utf8output /out:"dist\ThermControl.exe" /r:System.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll ThermControl.cs Program.cs
pause
