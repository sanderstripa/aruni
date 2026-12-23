param([string]$Destination)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$pin=Get-Content (Join-Path $repo 'installer-core.json') -Raw | ConvertFrom-Json
if($pin.repository -ne 'sanderstripa/connect' -or $pin.commit -notmatch '^[a-f0-9]{40}$'){throw 'Invalid shared installer pin'}
if(!$Destination){$Destination=Join-Path $repo '.connect-installer-source'}
if(!(Test-Path (Join-Path $Destination '.git'))){
 git init $Destination | Out-Host
 if($LASTEXITCODE){throw 'Core checkout initialization failed'}
 git -C $Destination remote add origin "https://github.com/$($pin.repository).git" | Out-Host
 if($LASTEXITCODE){throw 'Core remote setup failed'}
}
$current=git -C $Destination rev-parse HEAD 2>$null
foreach($relative in @('products/aruni.json','ui-review.cjs')){
 $stamped=Join-Path $Destination (Join-Path $pin.path $relative)
 if(Test-Path -LiteralPath $stamped){
  git -C $Destination checkout -- ($pin.path + '/' + $relative) 2>$null
 }
}
if($current -ne $pin.commit){
 if(git -C $Destination status --porcelain --untracked-files=no){throw 'Shared core has local source changes'}
 git -C $Destination fetch --depth 1 origin $pin.commit | Out-Host
 if($LASTEXITCODE){throw 'Pinned installer core fetch failed'}
 git -C $Destination checkout --detach $pin.commit | Out-Host
 if($LASTEXITCODE){throw 'Pinned installer core checkout failed'}
}
if((git -C $Destination rev-parse HEAD) -ne $pin.commit){throw 'Installer core revision mismatch'}
$coreRoot=Join-Path $Destination $pin.path
& (Join-Path $PSScriptRoot 'sync-aruni-installer-product.ps1') -CoreRoot $coreRoot
Write-Output $coreRoot
