[CmdletBinding()]
param(
  [Parameter(Mandatory=$true)][string]$ChromiumOut,
  [Parameter(Mandatory=$true)][string]$InstallerCheckout,
  [Parameter(Mandatory=$true)][string]$VpnRuntime,
  [Parameter(Mandatory=$true)][string]$AdblockDll,
  [Parameter(Mandatory=$true)][string]$SpeechDll,
  [Parameter(Mandatory=$true)][string]$OutputDirectory,
  [string]$Go = 'go'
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
$installerCore = Join-Path $InstallerCheckout $pin.path
$output = Join-Path $OutputDirectory "Aruni-$version-Preview-Release-x64.exe"
$payload = Join-Path $OutputDirectory "Aruni-$version-Chromium-payload.zip"
if ((Test-Path -LiteralPath $output) -or (Test-Path -LiteralPath $payload)) {
  throw 'The selected output directory already contains an Aruni installer or payload'
}
$commit = (& git -C $repo rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0) { throw 'Could not identify the Aruni source revision' }
& python -B (Join-Path $PSScriptRoot 'prepare_installer.py') $InstallerCheckout
if ($LASTEXITCODE -ne 0) { throw 'Could not prepare the Aruni installer source' }
& $Go build -trimpath -ldflags '-s -w -H=windowsgui' -o (Join-Path $chromeBin 'aruni-settings.exe') (Join-Path $PSScriptRoot 'service/main.go')
if ($LASTEXITCODE -ne 0) { throw 'Could not build the settings helper' }
& python -B (Join-Path $PSScriptRoot 'pack_installer_payload.py') --chrome-bin $chromeBin --vpn $VpnRuntime --adblock-dll $AdblockDll --speech-dll $SpeechDll --output $payload
if ($LASTEXITCODE -ne 0) { throw 'Could not package the Aruni runtime' }
& (Join-Path $installerCore 'build.ps1') -Product soulu -PayloadPath $payload -Version $version -OutFile $output -ProductCommit $commit -Go $Go
if ($LASTEXITCODE -ne 0) { throw 'Could not build the Aruni installer' }
if (!(Test-Path -LiteralPath $output -PathType Leaf)) { throw 'The installer build produced no executable' }
if ((Get-Item -LiteralPath $output).VersionInfo.ProductVersion -cne "$version Preview") {
  throw 'The Windows installer version resource does not match the Aruni release'
}
Get-FileHash -LiteralPath $output -Algorithm SHA256
