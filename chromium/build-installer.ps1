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
$executableVersion = (Get-Item -LiteralPath $executable).VersionInfo
if ($executableVersion.FileVersion -cne $lock.chromium.version) {
  throw 'The packaged file version does not match the Chromium source lock'
}
if ($executableVersion.ProductVersion -cne "$version Developer Preview") {
  throw "The packaged browser reports '$($executableVersion.ProductVersion)', expected '$version Developer Preview'"
}
$pin = Get-Content -LiteralPath (Join-Path $repo 'installer-core.json') -Raw | ConvertFrom-Json
$output = Join-Path $OutputDirectory "Aruni-$version-Preview-Release-x64.exe"
$online = Join-Path $OutputDirectory "Aruni-$version-Online-Setup-x64.exe"
$payload = Join-Path $OutputDirectory "Aruni-$version-Update-x64.zip"
if ((Test-Path -LiteralPath $output) -or (Test-Path -LiteralPath $payload) -or (Test-Path -LiteralPath $online)) {
  throw 'The selected output directory already contains an Aruni installer or payload'
}
& $Go build -trimpath -ldflags '-s -w -H=windowsgui' -o (Join-Path $chromeBin 'aruni-settings.exe') (Join-Path $PSScriptRoot 'service/main.go')
if ($LASTEXITCODE -ne 0) { throw 'Could not build the settings helper' }
$updateCore = Join-Path $chromeBin 'UpdateCore.exe'
Push-Location (Join-Path $repo 'update-core')
try {
  & $Go build -trimpath -ldflags "-s -w -H=windowsgui -X main.product=Aruni -X main.repo=aruni -X main.current=$version" -o $updateCore .
  if ($LASTEXITCODE -ne 0) { throw 'Could not build Update Core' }
} finally {
  Pop-Location
}
& python -B (Join-Path $PSScriptRoot 'pack_installer_payload.py') --chrome-bin $chromeBin --vpn $VpnRuntime --adblock-dll $AdblockDll --speech-dll $SpeechDll --output $payload
if ($LASTEXITCODE -ne 0) { throw 'Could not package the Aruni runtime' }
$verification = Start-Process -FilePath $updateCore -ArgumentList @('--verify-package', ('"' + [IO.Path]::GetFullPath($payload) + '"')) -WindowStyle Hidden -Wait -PassThru
if ($verification.ExitCode -ne 0) { throw 'Update Core rejected the release ZIP' }
$coreRoot = $null
if ($InstallerCheckout) {
  $coreRoot = Join-Path $InstallerCheckout $pin.path
  $revision = (& git -C $InstallerCheckout rev-parse HEAD).Trim()
  if ($LASTEXITCODE -ne 0 -or $revision -cne $pin.commit) { throw 'Installer checkout does not match the pinned revision' }
}
& (Join-Path $repo 'scripts/build-connect-installer.ps1') -PayloadPath $payload -Version $version -OutFile $output -CoreRoot $coreRoot -Go $Go -TestUI:$TestUI -BuildOnline
if ($LASTEXITCODE -ne 0) { throw 'Could not build the Aruni installer' }
if (!(Test-Path -LiteralPath $output -PathType Leaf)) { throw 'The installer build produced no executable' }
& (Join-Path $repo 'scripts/write-sha256sums.ps1') -Directory $OutputDirectory -Files @($output, $payload, $online)
if ($LASTEXITCODE -ne 0) { throw 'Could not write installer SHA256SUMS' }
Copy-Item -LiteralPath (Join-Path $OutputDirectory 'SHA256SUMS') -Destination (Join-Path $OutputDirectory 'SHA256SUMS.txt')
Get-FileHash -LiteralPath $output -Algorithm SHA256
