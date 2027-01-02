param(
 [Parameter(Mandatory=$true)][string]$PayloadPath,
 [string]$Version,
 [Parameter(Mandatory=$true)][string]$OutFile,
 [string]$ExtensionPath,[string]$ExpectedExecutable,[string]$CoreRoot,[string]$Go='go',
 [switch]$TestUI,[switch]$BuildOnline
)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$canonicalVersion=& (Join-Path $repo 'scripts/get-aruni-version.ps1')
if($Version -and $Version -cne $canonicalVersion){throw 'Installer version must match the canonical Aruni version'}
$Version=$canonicalVersion
if([IO.Path]::GetFileName($OutFile) -ne "Aruni-$Version-Preview-Release-x64.exe"){throw 'Installer filename must include the product version'}
if(!$CoreRoot){
 $localCore=Join-Path $repo 'installer-core'
 if(Test-Path (Join-Path $localCore 'build.ps1')){$CoreRoot=$localCore}
 else{
  $pin=Get-Content (Join-Path $repo 'installer-core.json') -Raw | ConvertFrom-Json
  if($pin.repository -ne 'sanderstripa/connect' -or $pin.commit -notmatch '^[a-f0-9]{40}$'){throw 'Invalid shared installer pin'}
  $checkout=Join-Path $repo '.connect-installer-source'
  if(!(Test-Path (Join-Path $checkout '.git'))){
   git init $checkout
   if($LASTEXITCODE){throw 'Core checkout initialization failed'}
   git -C $checkout remote add origin "https://github.com/$($pin.repository).git"
   if($LASTEXITCODE){throw 'Core remote setup failed'}
  }
  $current=git -C $checkout rev-parse HEAD 2>$null
  if($current -ne $pin.commit){
   if(git -C $checkout status --porcelain --untracked-files=no){throw 'Shared core has local source changes'}
   git -C $checkout fetch --depth 1 origin $pin.commit
   if($LASTEXITCODE){throw 'Pinned installer core fetch failed'}
   git -C $checkout checkout --detach $pin.commit
   if($LASTEXITCODE){throw 'Pinned installer core checkout failed'}
  }
  if((git -C $checkout rev-parse HEAD) -ne $pin.commit){throw 'Installer core revision mismatch'}
  $CoreRoot=Join-Path $checkout $pin.path
 }
}
$core=(Resolve-Path -LiteralPath $CoreRoot).Path
foreach($required in @('adapters/aruni/adapter_windows.go','cmd/aruni/main_windows.go','products/aruni.json','core/web/aruni-theme.css')){
 if(!(Test-Path -LiteralPath (Join-Path $core $required))){throw "Pinned installer core is missing $required"}
}
& (Join-Path $PSScriptRoot 'sync-aruni-installer-product.ps1') -CoreRoot $core
$sourceCommit=(git -C $repo rev-parse HEAD).Trim()
& (Join-Path $core 'build.ps1') -Product 'aruni' -PayloadPath $PayloadPath -Version $Version -OutFile $OutFile -ExtensionPath $ExtensionPath -ExpectedExecutable $ExpectedExecutable -ProductCommit $sourceCommit -Go $Go
if($LASTEXITCODE){throw 'Shared installer build failed'}
$manifestPath="$OutFile.build.json"
$manifest=Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
if($manifest.product -cne 'aruni' -or $manifest.version -cne $canonicalVersion -or $manifest.productCommit -cne $sourceCommit){throw 'Built installer version/source does not match Aruni'}
if($TestUI){
 $review=Join-Path $repo '.tmp/installer-review'
 & (Join-Path $core 'test-ui.ps1') -OutputDirectory $review
 if($LASTEXITCODE){throw 'Shared installer UI checks failed'}
}

if($BuildOnline){
 $onlineOutput=Join-Path (Split-Path -Parent ([IO.Path]::GetFullPath($OutFile))) "Aruni-$Version-Online-Setup-x64.exe"
 Push-Location $core
 try {
  & $Go test ./cmd/aruni-online
  if($LASTEXITCODE){throw 'Online installer tests failed'}
  Copy-Item -LiteralPath 'cmd/aruni/resources_windows_amd64.syso' -Destination 'cmd/aruni-online/resources_windows_amd64.syso' -Force
  & $Go build -tags production -trimpath -buildvcs=false -ldflags '-s -w -H windowsgui' -o $onlineOutput ./cmd/aruni-online
  if($LASTEXITCODE){throw 'Online installer build failed'}
 } finally { Pop-Location }
}
