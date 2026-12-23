param([string]$Go='go',[switch]$SkipBuild)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$core=[string](& (Join-Path $PSScriptRoot 'fetch-installer-core.ps1') | Select-Object -Last 1)
if(!(Test-Path -LiteralPath (Join-Path $core 'build.ps1'))){throw "Pinned installer core is missing at $core"}
$work=Join-Path $repo '.tmp/installer-core-test'
if(Test-Path $work){Remove-Item $work -Recurse -Force}
Copy-Item -LiteralPath $core -Destination $work -Recurse
$payload=Join-Path $repo '.tmp/Aruni-fixture-payload.zip'
if(Test-Path $payload){Remove-Item $payload -Force}
python -B (Join-Path $PSScriptRoot 'make-installer-fixture.py') --output $payload
if($LASTEXITCODE){throw 'Fixture payload creation failed'}
Copy-Item -LiteralPath $payload -Destination (Join-Path $work 'adapters/aruni/payload.zip') -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'aruni_migration_windows_test.go') -Destination (Join-Path $work 'adapters/aruni/aruni_migration_windows_test.go') -Force
$previous=$env:CONNECT_INSTALLER_CI_TEST
try{
 if($env:GITHUB_ACTIONS -eq 'true'){$env:CONNECT_INSTALLER_CI_TEST='1'}
 Push-Location $work
 try{
  & $Go test -count=1 -v ./adapters/aruni ./products ./core
  if($LASTEXITCODE){throw 'Shared Aruni installer tests failed'}
 }finally{Pop-Location}
 if(!$SkipBuild){
  $version=& (Join-Path $PSScriptRoot 'get-aruni-version.ps1')
  $outDir=Join-Path $repo '.tmp/installer-build'
  if(Test-Path $outDir){Remove-Item $outDir -Recurse -Force}
  New-Item -ItemType Directory -Force $outDir | Out-Null
  $outFile=Join-Path $outDir "Aruni-$version-Preview-Release-x64.exe"
  & (Join-Path $PSScriptRoot 'build-connect-installer.ps1') -PayloadPath $payload -Version $version -OutFile $outFile -CoreRoot $core -Go $Go
  if($LASTEXITCODE){throw 'Fixture installer build failed'}
  Copy-Item -LiteralPath $payload -Destination (Join-Path $outDir "Aruni-$version-Chromium-payload.zip")
  & (Join-Path $PSScriptRoot 'write-sha256sums.ps1') -Directory $outDir
 }
}finally{$env:CONNECT_INSTALLER_CI_TEST=$previous}
