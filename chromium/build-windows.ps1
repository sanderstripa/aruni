[CmdletBinding()]
param(
  [Parameter(Mandatory=$true)][string]$WorkRoot,
  [ValidateRange(1,64)][int]$Jobs = 8,
  [switch]$PrepareOnly,
  [switch]$Dev
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$lock = Get-Content "$PSScriptRoot/source-lock.json" -Raw | ConvertFrom-Json
function Invoke-Checked {
  param([string]$Program, [string[]]$Arguments)
  & $Program @Arguments
  if ($LASTEXITCODE -ne 0) { throw "$Program exited with $LASTEXITCODE" }
}
if (!(Test-Path "$repo/.git")) { throw 'Use a git checkout of Aruni' }
$branch = (& git -C $repo branch --show-current).Trim()
if ($branch -cnotin @('main', 'chromium-native', 'chromium-preview')) {
  throw 'Build only the main, chromium-native or chromium-preview branch'
}
New-Item -ItemType Directory -Force $WorkRoot | Out-Null
$WorkRoot = (Resolve-Path $WorkRoot).Path
$environmentReport = Join-Path $WorkRoot 'chromium-environment.json'
Invoke-Checked python @("$PSScriptRoot/check_builder.py", '--work-root', $WorkRoot,
  '--output', $environmentReport)
if (!$env:vs2026_install) {
  $builder = Get-Content -LiteralPath $environmentReport -Raw | ConvertFrom-Json
  $env:vs2026_install = $builder.visual_studio[0]
}
$depot = Join-Path $WorkRoot 'depot_tools'
$checkout = Join-Path $WorkRoot 'chromium'
$src = Join-Path $checkout 'src'
$env:DEPOT_TOOLS_UPDATE = '0'
$env:DEPOT_TOOLS_WIN_TOOLCHAIN = '0'
if (!(Test-Path "$depot/.git")) {
  Invoke-Checked git @('clone', '--no-checkout', $lock.depot_tools.url, $depot)
  Invoke-Checked git @('-C', $depot, 'checkout', '--detach', $lock.depot_tools.revision)
}
$actualDepot = (& git -C $depot rev-parse HEAD).Trim()
if ($actualDepot -cne $lock.depot_tools.revision) { throw 'Existing depot_tools differs from source lock' }
$env:PATH = "$depot;$env:PATH"
if (!(Test-Path -LiteralPath (Join-Path $depot 'python3_bin_reldir.txt'))) {
  Invoke-Checked (Join-Path $depot 'bootstrap/win_tools.bat') @()
}
New-Item -ItemType Directory -Force $checkout | Out-Null
if (!(Test-Path "$src/.git")) {
  Invoke-Checked git @('init', $src)
  Invoke-Checked git @('-C', $src, 'remote', 'add', 'origin', $lock.chromium.url)
  Invoke-Checked git @('-C', $src, '-c', 'core.longpaths=true', 'fetch', '--depth=1', 'origin', $lock.chromium.revision)
  Invoke-Checked git @('-C', $src, 'checkout', '--detach', 'FETCH_HEAD')
}
$actual = (& git -C $src rev-parse HEAD).Trim()
if ($actual -cne $lock.chromium.revision) { throw 'Existing Chromium checkout differs from source lock; use a separate work root' }
$gclient = "solutions = [{'name': 'src', 'url': '$($lock.chromium.url)', 'managed': False, 'custom_deps': {}, 'custom_vars': {}}]`ntarget_os = ['win']`n"
$gclientPath = Join-Path $checkout '.gclient'
if (Test-Path $gclientPath) {
  if ((Get-Content $gclientPath -Raw) -cne $gclient) { throw 'Existing .gclient differs; refusing to replace it' }
} else { [IO.File]::WriteAllText($gclientPath, $gclient) }
Push-Location $checkout
try {
  # The root is unmanaged and already checked above. A revision override makes
  # gclient manage the root and reject the generated overlay on subsequent runs.
  Invoke-Checked gclient.bat @('sync', '--no-history')
} finally { Pop-Location }
if ((& git -C $src rev-parse HEAD).Trim() -cne $lock.chromium.revision) {
  throw 'Dependency sync changed the pinned Chromium revision'
}
$root = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path -LiteralPath "$root/ui/third_party/bergamot-runtime.js")) {
  Invoke-Checked python @("$root/scripts/build-translation-runtime.py", '--bergamot-only')
}
Invoke-Checked python @("$PSScriptRoot/prepare_source.py", '--chromium-src', $src)
if ($PrepareOnly) { Write-Host 'Source prepared only; browser not built.'; return }
Push-Location $src
try {
  if ($Dev) {
    $outName = 'Aruni'
    $argsFile = 'args.gn'
    $targets = @('chrome')
  } else {
    $outName = 'AruniRel'
    $argsFile = 'args-rel.gn'
    $targets = @('chrome', 'mini_installer_archive')
  }
  $out = Join-Path $src "out/$outName"
  New-Item -ItemType Directory -Force $out | Out-Null
  Copy-Item "$PSScriptRoot/$argsFile" "$out/args.gn" -Force
  Invoke-Checked gn.bat @('gen', "out/$outName")
  Invoke-Checked autoninja.bat (@('-C', "out/$outName") + $targets + @('-j', "$Jobs", '-k', '0'))
  $version = (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'VERSION') -Raw).Trim()
  $result = [ordered]@{
    product = 'Aruni'
    version = $version
    channel = 'Preview'
    chromium = $lock.chromium
    aruni_commit = (& git -C $repo rev-parse HEAD).Trim()
    output = $out
    configuration = $(if ($Dev) { 'dev' } else { 'release' })
    native_compilation = 'passed'
    runtime_acceptance = 'NOT RUN'
    mandatory_features_complete = $false
    release_ready = $false
  }
  $result | ConvertTo-Json -Depth 10 | Set-Content (Join-Path $WorkRoot 'chromium-build-result.json') -Encoding utf8
  if ($Dev) {
    Write-Host "Compiled: $out/chrome.exe. No accepted portable ZIP has been produced."
  } else {
    Write-Host "Compiled: $out/chrome.exe and mini_installer_archive under $out."
  }
} finally { Pop-Location }
