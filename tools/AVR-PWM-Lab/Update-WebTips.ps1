#requires -Version 7.3
[CmdletBinding()]
param(
 [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Revision,
 [string]$Lab=(Get-Location).Path,
 [string]$Python
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$oldHash='67933069f450ca9fbf9a3a3308da8a030d971c336db1dfe00cedbb8e19da12ad'
$newHash='3f3fd5510a8e69130d3b81d2dd16f69c42aca9cc465eef79306b68f80829b853'
$Lab=[IO.Path]::GetFullPath($Lab)
if(!$Python){$Python=Join-Path $Lab '.venv\Scripts\python.exe'}
if(!(Test-Path -LiteralPath $Python -PathType Leaf)){throw 'Specify -Python path to laboratory python.exe'}
if(Get-NetTCPConnection -LocalPort 8770 -State Listen -ErrorAction SilentlyContinue){throw 'Stop WEB with Ctrl+C before updating.'}
$ui=Join-Path $Lab 'web\index.html'
$build=Join-Path $Lab 'firmware\build-info.json'
$verifier=Join-Path $Lab 'firmware\build_manifest.py'
$receipt=Join-Path $Lab 'FLASH_VERIFIED_SHA256.txt'
& $Python -I $verifier --verify
$info=Get-Content -LiteralPath $build -Raw | ConvertFrom-Json -AsHashtable
if((Get-Content -LiteralPath $receipt -Raw).Trim() -ine $info.artifacts['monitor.hex']){throw 'Flash receipt differs from verified build'}
$actual=(Get-FileHash -LiteralPath $ui -Algorithm SHA256).Hash
if($actual -ieq $newHash -and $info.source_files['web/index.html'] -ieq $newHash){Write-Host 'WEB_TIPS_ALREADY_INSTALLED';return}
if($actual -ine $oldHash -or $info.source_files['web/index.html'] -ine $oldHash){throw 'Unexpected previous UI. No files replaced.'}
$beforeUI=Join-Path $Lab 'web\index.before-web-tips.html'
$beforeBuild=Join-Path $Lab 'firmware\build-info.before-web-tips.json'
if((Test-Path -LiteralPath $beforeUI) -or (Test-Path -LiteralPath $beforeBuild)){throw 'Old UI backup already exists; inspect before retrying.'}
$tmp=Join-Path $Lab ('.tips-download-'+[guid]::NewGuid().ToString('N')+'.html')
$staged=Join-Path $Lab ('.tips-manifest-'+[guid]::NewGuid().ToString('N')+'.json')
try{
 $url="https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$Revision/tools/AVR-PWM-Lab/web/index.html"
 Invoke-WebRequest -Uri $url -OutFile $tmp
 if((Get-FileHash -LiteralPath $tmp -Algorithm SHA256).Hash -ine $newHash){throw 'New UI SHA256 mismatch'}
 $originalManifest=(Get-FileHash -LiteralPath $build -Algorithm SHA256).Hash.ToLowerInvariant()
 # Record a host-only transition. All firmware artifact digests remain unchanged.
 $info.source_files['web/index.html']=$newHash
 $info['ui_update']=[ordered]@{
  kind='host-ui-only'; source_revision=$Revision.ToLowerInvariant()
  old_ui_sha256=$oldHash; new_ui_sha256=$newHash
  original_build_manifest_sha256=$originalManifest
  applied_utc=[DateTime]::UtcNow.ToString('o')
 }
 $info | ConvertTo-Json -Depth 30 | Set-Content -Encoding utf8 -LiteralPath $staged
 Copy-Item -LiteralPath $ui -Destination $beforeUI
 Copy-Item -LiteralPath $build -Destination $beforeBuild
 try{
  Copy-Item -LiteralPath $tmp -Destination $ui -Force
  Copy-Item -LiteralPath $staged -Destination $build -Force
  & $Python -I $verifier --verify
  if((Get-FileHash -LiteralPath (Join-Path $Lab 'firmware\monitor.hex') -Algorithm SHA256).Hash -ine $info.artifacts['monitor.hex']){throw 'HEX changed'}
 }catch{
  Copy-Item -LiteralPath $beforeUI -Destination $ui -Force
  Copy-Item -LiteralPath $beforeBuild -Destination $build -Force
  throw
 }
 Write-Host "WEB_TIPS_UPDATE_PASS: $Lab"
 Write-Host 'Original manifest and UI retained; HEX and flash receipt unchanged. No MCU programming.'
}finally{
 if(Test-Path -LiteralPath $tmp){Remove-Item -LiteralPath $tmp}
 if(Test-Path -LiteralPath $staged){Remove-Item -LiteralPath $staged}
}
