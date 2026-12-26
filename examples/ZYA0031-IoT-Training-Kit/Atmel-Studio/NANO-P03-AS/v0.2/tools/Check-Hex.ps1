#Requires -Version 5.1
param([Parameter(Mandatory=$true)][string]$Hex)
$ErrorActionPreference='Stop'
$base=0L; $eof=$false; $count=0; $highest=-1; $lowest=0x10000
foreach($line in Get-Content -LiteralPath $Hex) {
    $s=$line.Trim()
    if (!$s) {continue}
    if ($eof -or $s -notmatch '^:[0-9A-Fa-f]+$' -or ($s.Length-1)%2) {throw "Malformed Intel HEX: $s"}
    $bytes=@(for($i=1;$i -lt $s.Length;$i+=2){[Convert]::ToInt32($s.Substring($i,2),16)})
    if ($bytes.Count -lt 5 -or $bytes.Count -ne ($bytes[0]+5)) {throw 'Bad HEX length'}
    $sum=0; foreach($v in $bytes){$sum+=$v}
    if ($sum%256) {throw 'Bad HEX checksum'}
    $offset=256*$bytes[1]+$bytes[2]; $type=$bytes[3]; $n=$bytes[0]
    switch($type) {
        0 {
            $addr=$base+$offset
            if ($n -gt 0) {
                if ($addr -lt 0 -or ($addr+$n) -gt 0x7E80) {throw 'HEX crosses application boundary 0x7E80 (Urboot)'}
                $count+=$n; $highest=[Math]::Max($highest,($addr+$n-1)); $lowest=[Math]::Min($lowest,$addr)
            }
        }
        1 {if($n -ne 0 -or $offset -ne 0){throw 'Bad EOF'}; $eof=$true}
        2 {if($n -ne 2 -or $offset -ne 0){throw 'Bad segment address'}; $base=16L*(256*$bytes[4]+$bytes[5])}
        4 {if($n -ne 2 -or $offset -ne 0){throw 'Bad linear address'}; $base=65536L*(256*$bytes[4]+$bytes[5])}
        default {throw "Unexpected HEX type $type"}
    }
}
if (!$eof -or $count -eq 0 -or $lowest -ne 0) {throw 'Missing application data/reset vector or EOF'}
Write-Host ('HEX PASS: {0} data bytes, highest 0x{1:X4}; Urboot boundary 0x7E80' -f $count,$highest)
