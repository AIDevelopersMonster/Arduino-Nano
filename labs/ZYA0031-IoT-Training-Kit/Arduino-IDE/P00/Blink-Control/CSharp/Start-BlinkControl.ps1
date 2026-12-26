param([switch]$SelfTest)
$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSEdition -ne 'Desktop') {
    throw 'Run this launcher with Windows PowerShell 5.1 (powershell.exe), not pwsh.exe.'
}
if ([Threading.Thread]::CurrentThread.ApartmentState -ne 'STA') {
    throw 'Use powershell.exe -STA -NoProfile -File Start-BlinkControl.ps1'
}
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
$source = Join-Path $PSScriptRoot 'BlinkControl.cs'
$refs = @(
    [System.IO.Ports.SerialPort].Assembly.Location
    [System.Windows.Forms.Form].Assembly.Location
    [System.Drawing.Color].Assembly.Location
)
Add-Type -Path $source -ReferencedAssemblies $refs
[Kontakts.Nano.BlinkApp]::SelfTest()
Write-Host 'C# compile and protocol self-test PASS'
if (-not $SelfTest) { [Kontakts.Nano.BlinkApp]::Run() }
