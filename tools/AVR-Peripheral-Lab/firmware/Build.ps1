param(
    [string]$Toolchain="$env:USERPROFILE\Tools\AVR-GCC\4.0.0\avr8-gnu-toolchain-win32_x86_64\bin",
    [string]$Python="python"
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Set-Location $PSScriptRoot
$gcc=Join-Path $Toolchain 'avr-gcc.exe'
& $gcc --version
& $Python .\verify_registers.py $gcc
& $gcc -mmcu=atmega328pb -DF_CPU=16000000UL -std=gnu11 -Os -g -Wall -Wextra -Werror -o monitor.elf monitor.c
& (Join-Path $Toolchain 'avr-objcopy.exe') -O ihex -R .eeprom monitor.elf monitor.hex
& (Join-Path $Toolchain 'avr-objdump.exe') -d -S monitor.elf | Set-Content monitor.lst
& (Join-Path $Toolchain 'avr-size.exe') monitor.elf
& $Python .\verify_image.py monitor.hex | Tee-Object -FilePath image-check.json
Get-FileHash monitor.c,monitor.elf,monitor.hex -Algorithm SHA256
Write-Host 'Build only: application range checked. No device programming.'
