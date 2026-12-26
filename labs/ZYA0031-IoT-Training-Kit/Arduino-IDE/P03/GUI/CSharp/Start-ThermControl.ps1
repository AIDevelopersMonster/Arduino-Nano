param([switch]$SelfTest)
$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSEdition -ne 'Desktop') { throw 'Run with Windows PowerShell 5.1 (powershell.exe -STA).' }
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
$refs = @([System.IO.Ports.SerialPort].Assembly.Location, [System.Windows.Forms.Form].Assembly.Location, [System.Drawing.Color].Assembly.Location, [System.Text.RegularExpressions.Regex].Assembly.Location)
Add-Type -Path (Join-Path $PSScriptRoot 'ThermControl.cs') -ReferencedAssemblies $refs
[Kontakts.NanoP03.ThermApp]::SelfTest()
Write-Host 'C# compile and THERM/1 protocol self-test PASS'
if (-not $SelfTest) { [Kontakts.NanoP03.ThermApp]::Run() }
