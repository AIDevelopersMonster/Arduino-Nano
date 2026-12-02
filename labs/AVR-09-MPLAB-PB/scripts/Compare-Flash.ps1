# New offline helper. No hardware access.
param(
    [Parameter(Mandatory)][string]$Before,
    [Parameter(Mandatory)][string]$After,
    [switch]$UrbootOnly
)
$ErrorActionPreference = 'Stop'
$a = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Before).Path)
$b = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $After).Path)
if ($a.Length -ne 32768 -or $b.Length -ne 32768) { throw 'Both input files must be full 32768-byte flash dumps.' }
$start = if ($UrbootOnly) { 0x7E80 } else { 0 }
$diff = @(for ($i = $start; $i -lt 32768; $i++) {
    if ($a[$i] -ne $b[$i]) {
        [pscustomobject]@{Address=('0x{0:X4}' -f $i); Before=('{0:X2}' -f $a[$i]); After=('{0:X2}' -f $b[$i])}
    }
})
Get-FileHash -LiteralPath $Before,$After | Format-List
$diff | Format-Table -AutoSize
"DIFFERENT BYTES = $($diff.Count)"
if ($diff.Count -eq 0) { 'COMPARE: PASS'; exit 0 }
'COMPARE: DIFFERENT'; exit 1
