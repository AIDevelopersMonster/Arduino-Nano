# Archive ORIGINAL verified firmware files. Local file operations only.
param(
    [string]$Source="$env:USERPROFILE\Desktop\NANO\AVR-Peripheral-Lab\versions\eb7766fdffe7\firmware",
    [string]$OutputRoot="$env:USERPROFILE\Desktop\NANO\AVR-Peripheral-Lab\archive"
)
$ErrorActionPreference='Stop'
$expected=[ordered]@{
    "monitor.c"="FAB05067A71D1DBFBA9CC1A521BDC56CF769D75199EF75F7CF8AE914A70C2080"
    "monitor.elf"="DDC59DD61E4974C71973834840987C5BC7E009ABD899DFD871D5AAB0216B01F7"
    "monitor.hex"="26DF45439E47ACB57401CFBBF959E034CCA4A15839A20BFD695593525385D2D"
}
$names=@("monitor.c","monitor.elf","monitor.hex","monitor.lst")
if(Test-Path -LiteralPath (Join-Path $Source "image-check.json") -PathType Leaf){$names+="image-check.json"}
foreach($name in $names){
    $path=Join-Path $Source $name
    if(!(Test-Path -LiteralPath $path -PathType Leaf)){throw "Original file missing: $name"}
    if($expected.Contains($name) -and (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -cne $expected[$name]){
        throw "Original SHA256 mismatch: $name. Do not substitute a rebuilt file."
    }
}
$dest=Join-Path $OutputRoot ("AVRPL-0.1.1-"+(Get-Date -Format "yyyyMMdd-HHmmss")+"-"+[guid]::NewGuid().ToString("N").Substring(0,8))
New-Item -ItemType Directory -Path $dest -Force | Out-Null
$records=[ordered]@{}
foreach($name in $names){
    $src=Join-Path $Source $name
    $out=Join-Path $dest $name
    $before=(Get-FileHash -LiteralPath $src -Algorithm SHA256).Hash
    Copy-Item -LiteralPath $src -Destination $out
    $after=(Get-FileHash -LiteralPath $out -Algorithm SHA256).Hash
    if($before -cne $after){throw "Copy SHA256 mismatch: $name"}
    if($expected.Contains($name) -and $after -cne $expected[$name]){throw "Original changed during archive: $name"}
    $records[$name]=[ordered]@{bytes=(Get-Item -LiteralPath $out).Length;sha256=$after.ToLowerInvariant();matches_recorded_build_hash= $(if($expected.Contains($name)){$true}else{$null})}
}
$meta=[ordered]@{
    baseline="AVRPL-0.1.1-CTC-API"
    firmware_commit="eb7766fdffe7907b7e4d2d0e317512fb3fb14d25"
    archive_utc=[DateTime]::UtcNow.ToString("o")
    artifacts=$records
    note="Original build hashes checked for C/ELF/HEX only. LST/image-check hashes recorded at export. No new build, MCU write or upload."
}
$meta | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $dest "artifact-manifest.json") -Encoding utf8
Write-Host "ORIGINAL_FIRMWARE_ARCHIVE_PASS" -ForegroundColor Green
Write-Host $dest
