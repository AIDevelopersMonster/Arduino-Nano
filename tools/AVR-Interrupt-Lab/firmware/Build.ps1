param(
 [string]$Toolchain="$env:USERPROFILE\Tools\AVR-GCC\4.0.0\avr8-gnu-toolchain-win32_x86_64\bin",
 [string]$Python="python"
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Set-Location $PSScriptRoot
& (Join-Path $Toolchain 'avr-gcc.exe') --version
& (Join-Path $Toolchain 'avr-gcc.exe') -mmcu=atmega328pb -DF_CPU=16000000UL -std=gnu11 -Os -g -Wall -Wextra -Werror -o monitor.elf monitor.c
& (Join-Path $Toolchain 'avr-objcopy.exe') -O ihex -R .eeprom monitor.elf monitor.hex
& (Join-Path $Toolchain 'avr-objdump.exe') -d -S monitor.elf | Set-Content monitor.lst
& (Join-Path $Toolchain 'avr-size.exe') monitor.elf
& $Python verify_image.py monitor.hex
Get-FileHash monitor.c,monitor.elf,monitor.hex,monitor.lst -Algorithm SHA256
Write-Host 'BUILD ONLY. No MCU writes.'
