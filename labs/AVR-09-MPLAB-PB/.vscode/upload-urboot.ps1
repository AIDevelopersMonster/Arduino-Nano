$ErrorActionPreference = 'Stop'

$projectRoot = Split-Path -Parent $PSScriptRoot
$hexPath = Join-Path $projectRoot 'out/AVR09-Blink-PB/default.hex'
if (-not (Test-Path -LiteralPath $hexPath -PathType Leaf)) {
    throw "HEX file not found: $hexPath"
}

$avrdude = Get-Command -Name avrdude.exe -CommandType Application
if ($avrdude.Version.Major -ne 8 -or $avrdude.Version.Minor -ne 3) {
    throw "Expected AVRDUDE 8.3 on PATH. Found $($avrdude.Version) at $($avrdude.Path)."
}

$hash = (Get-FileHash -LiteralPath $hexPath -Algorithm SHA256).Hash
Write-Host "HEX: $hexPath"
Write-Host "SHA-256: $hash"

if ((Read-Host 'Enter 1 to program COM3') -cne '1') {
    Write-Host 'Upload cancelled.'
    exit 1
}

# Keep the confirmed image stable through AVRDUDE's write and automatic verification.
$hexStream = [System.IO.File]::OpenRead($hexPath)
try {
    if ((Get-FileHash -InputStream $hexStream -Algorithm SHA256).Hash -cne $hash) {
        throw 'The HEX file changed after its hash was displayed. Run the task again.'
    }

    & $avrdude.Path -p m328pb -c urclock -P COM3 -b 115200 -D -x nometadata -v -U "flash:w:${hexPath}:i"
    exit $LASTEXITCODE
}
finally {
    $hexStream.Dispose()
}
