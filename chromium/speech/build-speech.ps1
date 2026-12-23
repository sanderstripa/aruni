# Build aruni_home_speech.dll (offline Home voice search, whisper.cpp v1.8.2).
# Run ONLY when no Chromium build (siso/ninja/autoninja) is running.
[CmdletBinding()]
param(
  [string]$CMake = 'C:\aruni-build\speech-tools\cmake\data\bin\cmake.exe',
  [string]$WhisperSource = 'C:\aruni-build\speech-src\whisper.cpp',
  [string]$WorkDirectory = 'C:\aruni-build\speech-work',
  [string]$OutputDirectory = 'C:\aruni-build\speech-runtime',
  [int]$Jobs = 2
)
$ErrorActionPreference = 'Stop'
$pinned = '4979e04f5dcaccb36057e059bbaed8a2f5288315'
if (Get-Process siso,ninja,autoninja -ErrorAction SilentlyContinue) {
  throw 'A Chromium build is running; build the speech DLL afterwards, never in parallel'
}
if (!(Test-Path -LiteralPath $CMake -PathType Leaf)) { throw "CMake not found: $CMake" }
$head = (& git -C $WhisperSource rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0 -or $head -ne $pinned) { throw "whisper.cpp source must be at $pinned (found $head)" }
& $CMake -S $PSScriptRoot -B $WorkDirectory -G 'Visual Studio 18 2026' -A x64 `
  "-DFETCHCONTENT_SOURCE_DIR_WHISPER=$WhisperSource" -DFETCHCONTENT_FULLY_DISCONNECTED=ON
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
& $CMake --build $WorkDirectory --config Release --target aruni_home_speech --parallel $Jobs
if ($LASTEXITCODE -ne 0) { throw 'Speech DLL build failed' }
$dll = Get-ChildItem -LiteralPath $WorkDirectory -Recurse -Filter aruni_home_speech.dll |
  Where-Object { $_.FullName -match '\\Release\\' } | Select-Object -First 1
if (!$dll) { throw 'The build produced no aruni_home_speech.dll' }
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
Copy-Item -LiteralPath $dll.FullName -Destination (Join-Path $OutputDirectory 'aruni_home_speech.dll') -Force
Get-FileHash -LiteralPath (Join-Path $OutputDirectory 'aruni_home_speech.dll') -Algorithm SHA256
