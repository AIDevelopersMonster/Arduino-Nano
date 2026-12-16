#requires -Version 7.3
[CmdletBinding()]
param(
 [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Revision,
 [string]$Root="$env:USERPROFILE\Desktop\NANO\AVR-PWM-Lab",
 [string]$Python,
 [string]$Toolchain,
 [ValidatePattern('^COM[0-9]+$')][string]$Port='COM4',
 [switch]$NoBuild
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$Revision=$Revision.ToLowerInvariant()
$lab=Join-Path ([IO.Path]::GetFullPath($Root)) ("versions\"+$Revision.Substring(0,12))
$base="https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$Revision/tools/AVR-PWM-Lab"
$files=@('README.md','SOURCE_FILES.txt','Start-PWM.ps1','Install-PWM.ps1','firmware/monitor.c','firmware/verify_image.py','firmware/build_manifest.py','service/server.py','service/requirements.txt','web/index.html','tests/test_core.py')
New-Item -ItemType Directory -Force -Path $lab | Out-Null
$tmp=Join-Path $lab ('.download-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
try{
 $manifest=Join-Path $tmp 'SOURCE_SHA256.txt'
 Invoke-WebRequest -Uri "$base/SOURCE_SHA256.txt" -OutFile $manifest
 $hashes=@{}
 foreach($line in Get-Content -LiteralPath $manifest){
  if($line -notmatch '^([a-fA-F0-9]{64})  (.+)$'){throw "Malformed source manifest"}
  $h=$Matches[1];$f=$Matches[2]
  if($f -notin $files -or $hashes.ContainsKey($f)){throw "Unexpected/duplicate manifest path: $f"}
  $hashes[$f]=$h
 }
 if($hashes.Count -ne $files.Count){throw 'Incomplete source manifest'}
 foreach($f in $files){
  $staged=Join-Path $tmp $f
  New-Item -ItemType Directory -Force -Path (Split-Path $staged -Parent) | Out-Null
  Invoke-WebRequest -Uri "$base/$f" -OutFile $staged
  if((Get-FileHash -LiteralPath $staged -Algorithm SHA256).Hash -ine $hashes[$f]){
   throw "SHA256 mismatch: $f"
  }
  $dest=Join-Path $lab $f
  if(Test-Path -LiteralPath $dest){
   if((Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash -ine $hashes[$f]){
    throw "Existing local source differs; not overwritten: $dest"
   }
  }
 }
 foreach($f in $files){
  $dest=Join-Path $lab $f
  New-Item -ItemType Directory -Force -Path (Split-Path $dest -Parent) | Out-Null
  if(!(Test-Path -LiteralPath $dest)){Move-Item -LiteralPath (Join-Path $tmp $f) -Destination $dest}
  if((Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash -ine $hashes[$f]){throw "Installed source differs: $f"}
  if($f.EndsWith('.ps1')){Unblock-File -LiteralPath $dest}
 }
 $m=Join-Path $lab 'SOURCE_SHA256.txt'
 if(Test-Path -LiteralPath $m){
  if((Get-FileHash $m).Hash -ne (Get-FileHash $manifest).Hash){throw 'Existing source manifest differs'}
 }else{Copy-Item -LiteralPath $manifest -Destination $m}
 $Revision | Set-Content -Encoding ascii -LiteralPath (Join-Path $lab 'SOURCE_REVISION.txt')
}finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
$launcher=Join-Path $lab 'Start-PWM.ps1'
foreach($file in @($launcher,(Join-Path $lab 'Install-PWM.ps1'))){
 $tokens=$null;$errors=$null
 [void][System.Management.Automation.Language.Parser]::ParseFile($file,[ref]$tokens,[ref]$errors)
 if($errors.Count){$errors | Format-List;throw "PowerShell parse error: $file"}
}
$venv=Join-Path $lab '.venv'
$local=Join-Path $venv 'Scripts\python.exe'
if(!(Test-Path -LiteralPath $local -PathType Leaf)){
 if(!$Python){
  $py=Get-Command py.exe -CommandType Application -ErrorAction SilentlyContinue
  if($py){$Python=(& $py.Source -3 -I -c "import sys; print(sys.executable)").Trim()}
  else{$Python=(Get-Command python.exe -CommandType Application -ErrorAction Stop).Source}
 }
 if(!(Test-Path -LiteralPath $Python -PathType Leaf)){throw 'Specify -Python path to Python 3.9+ executable'}
 & $Python -I -c "import sys; assert sys.version_info >= (3,9); print(sys.version)"
 & $Python -I -m venv $venv
}
$req=Join-Path $lab 'service\requirements.txt'
$check="import importlib.metadata as m; import serial; from saleae import automation; assert m.version('pyserial') == '3.5' and m.version('logic2-automation') == '1.0.11'; print('HOST_IMPORT_PASS')"
try{& $local -I -c $check}
catch{
 & $local -I -m pip install --disable-pip-version-check -r $req
 & $local -I -c $check
}
& $local -I -m pip check
& $local -I -m pip freeze | Set-Content -Encoding utf8 -LiteralPath (Join-Path $lab 'host-freeze.txt')
Write-Host "INSTALL_PASS=$lab"
Write-Host 'No MCU programming. Existing external Python environments unchanged.'
if(!$NoBuild){
 $opts=@{Action='Build';Port=$Port;Python=$local}
 if($Toolchain){$opts.Toolchain=$Toolchain}
 & $launcher @opts
}else{Write-Host 'Download/installation only. Build not run.'}
