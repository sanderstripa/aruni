[CmdletBinding()]
param(
  [Parameter(Mandatory=$true)][string]$ChromiumOut,
  [string]$InstallerCheckout,
  [Parameter(Mandatory=$true)][string]$VpnRuntime,
  [Parameter(Mandatory=$true)][string]$AdblockDll,
  [Parameter(Mandatory=$true)][string]$SpeechDll,
  [Parameter(Mandatory=$true)][string]$OutputDirectory,
  [string]$Go = 'go',
  [switch]$TestUI
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$version = (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'VERSION') -Raw).Trim()
$chromeBin = Join-Path $ChromiumOut 'gen/chrome/installer/mini_installer/mini_installer/temp_installer_archive/Chrome-bin'
$executable = Join-Path $chromeBin 'chrome.exe'
$lock = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'source-lock.json') -Raw | ConvertFrom-Json
if (!(Test-Path -LiteralPath $executable -PathType Leaf)) {
  throw 'Build Chromium mini_installer_archive before packaging Aruni'
}
if ((Get-Item -LiteralPath $executable).VersionInfo.FileVersion -cne $lock.chromium.version) {
  throw 'The packaged file version does not match the Chromium source lock'
}
$pin = Get-Content -LiteralPath (Join-Path $repo 'installer-core.json') -Raw | ConvertFrom-Json
$output = Join-Path $OutputDirectory "Aruni-$version-Preview-Release-x64.exe"
$payload = Join-Path $OutputDirectory "Aruni-$version-Chromium-payload.zip"
if ((Test-Path -LiteralPath $output) -or (Test-Path -LiteralPath $payload)) {
  throw 'The selected output directory already contains an Aruni installer or payload'
}
& $Go build -trimpath -ldflags '-s -w -H=windowsgui' -o (Join-Path $chromeBin 'aruni-settings.exe') (Join-Path $PSScriptRoot 'service/main.go')
if ($LASTEXITCODE -ne 0) { throw 'Could not build the settings helper' }
& python -B (Join-Path $PSScriptRoot 'pack_installer_payload.py') --chrome-bin $chromeBin --vpn $VpnRuntime --adblock-dll $AdblockDll --speech-dll $SpeechDll --output $payload
if ($LASTEXITCODE -ne 0) { throw 'Could not package the Aruni runtime' }
$coreRoot = $null
if ($InstallerCheckout) {
  $coreRoot = Join-Path $InstallerCheckout $pin.path
  $revision = (& git -C $InstallerCheckout rev-parse HEAD).Trim()
  if ($LASTEXITCODE -ne 0 -or $revision -cne $pin.commit) { throw 'Installer checkout does not match the pinned revision' }
}
& (Join-Path $repo 'scripts/build-connect-installer.ps1') -PayloadPath $payload -Version $version -OutFile $output -CoreRoot $coreRoot -Go $Go -TestUI:$TestUI
if ($LASTEXITCODE -ne 0) { throw 'Could not build the Aruni installer' }
if (!(Test-Path -LiteralPath $output -PathType Leaf)) { throw 'The installer build produced no executable' }
& (Join-Path $repo 'scripts/write-sha256sums.ps1') -Directory $OutputDirectory -Files @($output, $payload)
if ($LASTEXITCODE -ne 0) { throw 'Could not write installer SHA256SUMS' }
Get-FileHash -LiteralPath $output -Algorithm SHA256
