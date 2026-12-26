param([switch]$SelfTest)
$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSEdition -ne 'Desktop') {
    throw 'Run with Windows PowerShell 5.1 (powershell.exe -STA), not pwsh.exe.'
}
if ([Threading.Thread]::CurrentThread.ApartmentState -ne 'STA') {
    throw 'Use: powershell.exe -STA -NoProfile -ExecutionPolicy Bypass -File Start-NightControl.ps1'
}
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
$source = Join-Path $PSScriptRoot 'NightControl.cs'
$refs = @(
    [System.IO.Ports.SerialPort].Assembly.Location
    [System.Windows.Forms.Form].Assembly.Location
    [System.Drawing.Color].Assembly.Location
    [System.Text.RegularExpressions.Regex].Assembly.Location
)
Add-Type -Path $source -ReferencedAssemblies $refs
[Kontakts.NanoP02.NightApp]::SelfTest()
Write-Host 'C# compile and NIGHT/1 protocol self-test PASS'
if (-not $SelfTest) { [Kontakts.NanoP02.NightApp]::Run($PSScriptRoot) }
