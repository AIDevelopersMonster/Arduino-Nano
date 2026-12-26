#Requires -Version 5.1
[CmdletBinding()]
param([string]$ToolchainBin="", [string]$DevicePack="", [string]$OutputDir="")
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
if (!$OutputDir) {$OutputDir=Join-Path $root 'build'}
[void](New-Item -ItemType Directory -Force -Path $OutputDir)
$out=(Resolve-Path -LiteralPath $OutputDir).Path
function Tool([string]$name) {
    if($ToolchainBin) {
        foreach($candidate in @((Join-Path $ToolchainBin "$name.exe"),(Join-Path $ToolchainBin $name))) {
            if(Test-Path -LiteralPath $candidate -PathType Leaf){return $candidate}
        }
        throw "Cannot find $name in ToolchainBin"
    }
    $c=Get-Command $name -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if(!$c){throw "Missing $name. Specify -ToolchainBin (the AVR GCC bin directory)."}
    return $c.Source
}
function Invoke-Tool([string]$exe,[string[]]$argv) {
    & $exe @argv
    if($LASTEXITCODE -ne 0){throw "$exe failed (exit $LASTEXITCODE)"}
}
$cc=Tool 'avr-gcc'; $cxx=Tool 'avr-g++'; $objcopy=Tool 'avr-objcopy'; $size=Tool 'avr-size'
$target=@('-mmcu=atmega328pb','-DF_CPU=16000000UL')
if($DevicePack) {
    $pack=(Resolve-Path -LiteralPath $DevicePack).Path
    $dev=Join-Path $pack 'gcc/dev/atmega328pb'
    $inc=Join-Path $pack 'include'
    if(!(Test-Path $dev) -or !(Test-Path $inc)){throw 'DevicePack must contain gcc/dev/atmega328pb and include'}
    $target+=@("-B$($dev.Replace('\','/'))/","-I$inc")
}
$opts=$target+@('-Os','-g','-flto','-ffunction-sections','-fdata-sections','-Wall','-Wextra','-std=gnu++11','-fno-exceptions','-fno-rtti','-fno-threadsafe-statics')
$objects=@()
# Remove only this project's stale outputs, never firmware or user data.
foreach($n in @('main.o','uart0.o','twi0.o','reset.o','NANO-P03-AS.elf','NANO-P03-AS.hex','NANO-P03-AS.map')) {
    $p=Join-Path $out $n; if(Test-Path -LiteralPath $p){Remove-Item -LiteralPath $p}
}
Invoke-Tool $cxx @('--version')
foreach($n in @('main','uart0','twi0')) {
    $source=Join-Path $root "firmware/$n.cpp"; $obj=Join-Path $out "$n.o"
    Invoke-Tool $cxx ($opts+@('-c',$source,'-o',$obj)); $objects+= $obj
}
$obj=Join-Path $out 'reset.o'
Invoke-Tool $cc ($target+@('-x','assembler-with-cpp','-c',(Join-Path $root 'firmware/reset.S'),'-o',$obj))
$objects+=$obj
$elf=Join-Path $out 'NANO-P03-AS.elf'; $hex=Join-Path $out 'NANO-P03-AS.hex'; $map=Join-Path $out 'NANO-P03-AS.map'
Invoke-Tool $cc ($target+@('-Os','-flto','-Wl,--gc-sections',"-Wl,-Map=$map")+ $objects + @('-lm','-o',$elf))
$lines=& $size '-A' $elf
if($LASTEXITCODE -ne 0){throw 'avr-size failed'}
$lines | ForEach-Object {Write-Host $_}
$sections=@{}
foreach($line in $lines){if($line -match '^\s*(\.\S+)\s+(\d+)\s+\d+'){ $sections[$matches[1]]=[int]$matches[2] }}
if(!$sections.ContainsKey('.text')){throw 'Could not parse avr-size output'}
$flash=[int]$sections['.text']+[int]$sections['.data']
$ram=[int]$sections['.data']+[int]$sections['.bss']+[int]$sections['.noinit']
Write-Host ("APP Flash=$flash / 32384; static SRAM=$ram / 2048; stack/local margin="+(2048-$ram))
if($flash -gt 32384 -or $ram -gt 2048){throw 'Image exceeds memory budget'}
if(2048-$ram -lt 384){Write-Warning 'Static SRAM margin <384 bytes. Measure stack before hardware test.'}
Invoke-Tool $objcopy @('-O','ihex','-R','.eeprom','-R','.fuse','-R','.lock','-R','.signature','-R','.usersignatures',$elf,$hex)
& (Join-Path $root 'tools/Check-Hex.ps1') -Hex $hex
Get-FileHash -Algorithm SHA256 -LiteralPath $hex | Format-List
Write-Host "AVR BUILD PASS: $hex"
