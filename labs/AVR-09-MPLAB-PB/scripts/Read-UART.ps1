# Reads application output, not the bootloader protocol. Opening a port may reset a Nano.
param([string]$Port = 'COM3', [ValidateRange(1,1000)][int]$Lines = 15)
$ErrorActionPreference = 'Stop'
$serial = [System.IO.Ports.SerialPort]::new($Port, 115200, 'None', 8, 'One')
$serial.ReadTimeout = 4000
try {
    $serial.Open()
    for ($i = 0; $i -lt $Lines; $i++) { $serial.ReadLine().TrimEnd() }
} finally { $serial.Close(); $serial.Dispose() }
