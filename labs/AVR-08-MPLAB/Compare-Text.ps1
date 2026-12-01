# Compare only the .text sections of two AVR ELF files.
# No programming, installs, PATH changes, or source changes.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ToolchainBin,
    [Parameter(Mandatory)][string]$ReferenceElf,
    [Parameter(Mandatory)][string]$CandidateElf,
    [ValidateRange(0, 2147483647)][int]$ExpectedLength = 0,
    [ValidatePattern('^([0-9A-Fa-f]{64})?$')][string]$ExpectedSHA256 = ''
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Resolve-File([string]$Path) {
    $item = Get-Item -LiteralPath $Path -ErrorAction Stop
    if ($item.PSIsContainer) { throw "Not a file: $Path" }
    return $item.FullName
}

$objcopy = Resolve-File (Join-Path $ToolchainBin 'avr-objcopy.exe')
$reference = Resolve-File $ReferenceElf
$candidate = Resolve-File $CandidateElf
$qa = Join-Path ([System.IO.Path]::GetTempPath()) ('AVR08-COMPARE-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $qa | Out-Null
$a = Join-Path $qa 'reference.text.bin'
$b = Join-Path $qa 'candidate.text.bin'

function Export-Text([string]$Elf, [string]$Output) {
    & $objcopy -O binary -j .text $Elf $Output
    if ($LASTEXITCODE -ne 0) { throw "avr-objcopy failed: $Elf" }
    if (-not (Test-Path -LiteralPath $Output -PathType Leaf)) {
        throw "No extracted file: $Output"
    }
    if ((Get-Item -LiteralPath $Output).Length -eq 0) {
        throw "Empty .text section: $Elf"
    }
}

Export-Text $reference $a
Export-Text $candidate $b
$bytesA = [System.IO.File]::ReadAllBytes($a)
$bytesB = [System.IO.File]::ReadAllBytes($b)
$hashA = (Get-FileHash -LiteralPath $a -Algorithm SHA256).Hash
$hashB = (Get-FileHash -LiteralPath $b -Algorithm SHA256).Hash
$equal = $bytesA.Length -eq $bytesB.Length
if ($equal) {
    for ($i = 0; $i -lt $bytesA.Length; $i++) {
        if ($bytesA[$i] -ne $bytesB[$i]) { $equal = $false; break }
    }
}
$hashMatch = $hashA -eq $hashB
$lengthMatch = ($ExpectedLength -eq 0) -or ($bytesA.Length -eq $ExpectedLength -and $bytesB.Length -eq $ExpectedLength)
$expectedMatch = (-not $ExpectedSHA256) -or ($hashA -ieq $ExpectedSHA256 -and $hashB -ieq $ExpectedSHA256)
[pscustomobject]@{
    ReferenceElf = $reference
    CandidateElf = $candidate
    ReferenceBytes = $bytesA.Length
    CandidateBytes = $bytesB.Length
    ReferenceSHA256 = $hashA
    CandidateSHA256 = $hashB
    ByteMatch = $equal
    HashMatch = $hashMatch
    ExpectedLengthMatch = $lengthMatch
    ExpectedHashMatch = $expectedMatch
    EvidenceDirectory = $qa
}
if (-not ($equal -and $hashMatch -and $lengthMatch -and $expectedMatch)) {
    throw 'TEXT COMPARISON FAILED. Evidence files retained.'
}
Write-Host 'TEXT COMPARISON PASS (not a hardware test)'
