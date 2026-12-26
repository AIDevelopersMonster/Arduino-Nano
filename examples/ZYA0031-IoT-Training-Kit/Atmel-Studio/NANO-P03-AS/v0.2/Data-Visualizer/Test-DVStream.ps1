#Requires -Version 5.1
[CmdletBinding()]
param([string]$Port = "COM4")
$ErrorActionPreference = 'Stop'
# Bench only: no power actuators. Does not write EEPROM.
$sp = [System.IO.Ports.SerialPort]::new($Port,115200,'None',8,'One')
$sp.Encoding = [Text.Encoding]::ASCII
$sp.ReadTimeout = 100
$sp.WriteTimeout = 1000
$sp.DtrEnable = $true
$sp.RtsEnable = $false
function Send([string]$s) { $sp.Write($s + "`n") }
function Wait-Text([string]$needle, [int]$ms = 2500) {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $buf = ''
    while ($sw.ElapsedMilliseconds -lt $ms) {
        try {
            $buf += [char]$sp.ReadByte()
            if ($buf.EndsWith($needle, [StringComparison]::Ordinal)) { return }
            if ($buf.Length -gt 2048) { $buf = $buf.Substring($buf.Length - 512) }
        } catch [TimeoutException] {}
    }
    throw "Timeout waiting for $needle"
}
function Get-Frame {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $buf = [Collections.Generic.List[byte]]::new()
    while ($sw.ElapsedMilliseconds -lt 2500) {
        try { $buf.Add([byte]$sp.ReadByte()) } catch [TimeoutException] { continue }
        while ($buf.Count -gt 0 -and $buf[0] -ne 3) { $buf.RemoveAt(0) }
        if ($buf.Count -ge 48) {
            if ($buf[47] -eq 252) { return ,($buf.GetRange(0,48).ToArray()) }
            $buf.RemoveAt(0)
        }
    }
    throw 'No complete Data Stream frame'
}
try {
    $sp.Open()
    Start-Sleep -Milliseconds 2500
    $sp.DiscardInBuffer()
    Send 'DVSTREAM 0'; Wait-Text "OK DVSTREAM 0`r`n"
    Send 'STREAM 0'; Wait-Text "OK STREAM 0`r`n"
    Send 'ID'; Wait-Text "ID NANO-P03-AS 0.2 THERM/1 ATmega328PB 16000000`r`n"
    Send 'RUN 0'; Wait-Text 'STATE STOP '
    Send 'SENSOR SIM'; Wait-Text 'SRC=SIM '
    Send 'SIM TEMP 25.5'; Wait-Text 'TEMP=25.50 '
    Start-Sleep -Milliseconds 300
    Send 'DVSTREAM 200'; Wait-Text "OK DVSTREAM 200`r`n"
    $prev = $null
    for ($i=0; $i -lt 6; $i++) {
        [byte[]]$f = Get-Frame
        $temp = [BitConverter]::ToSingle($f,1)
        $spC = [BitConverter]::ToSingle($f,5)
        $ap1 = [BitConverter]::ToSingle($f,17)
        $ap2 = [BitConverter]::ToSingle($f,21)
        $t = [BitConverter]::ToUInt32($f,37)
        $adc = [BitConverter]::ToUInt16($f,41)
        if ([single]::IsNaN($temp) -or [math]::Abs($temp-25.5) -gt 0.01 -or
            $ap1 -ne 0 -or $ap2 -ne 0 -or $f[43] -ne 0 -or $f[46] -ne 2 -or $adc -gt 1023) {
            throw ('Unexpected frame: ' + [BitConverter]::ToString($f))
        }
        if ($null -ne $prev) {
            $dt = ([long]$t - [long]$prev + 4294967296L) % 4294967296L
            if ($dt -lt 190 -or $dt -gt 400) { throw "Unexpected frame interval: $dt ms" }
        }
        $prev = $t
        Write-Host "FRAME $($i+1) PASS T=$t TEMP=$temp SP=$spC APPLIED=$ap1/$ap2 ADC=$adc FAULT=$($f[45])"
    }
    Send 'DVSTREAM 0'; Wait-Text "OK DVSTREAM 0`r`n"
    Start-Sleep -Milliseconds 450
    if ($sp.BytesToRead -ne 0) { throw 'Unexpected bytes after DVSTREAM 0 (check asynchronous events)' }
    Send 'GET'; Wait-Text 'STATE STOP '
    Write-Host 'DV STREAM HARDWARE PASS: 6 frames, cadence,STOP, format, return to THERM/1'
} finally {
    if ($sp.IsOpen) {
        try {
            Send 'DVSTREAM 0'; Send 'STREAM 0'; Send 'RUN 0'; Send 'SENSOR NTC'
            Start-Sleep -Milliseconds 150
        } catch { Write-Warning 'Cleanup not confirmed; check board STOP state' }
        $sp.Close()
    }
    $sp.Dispose()
}
