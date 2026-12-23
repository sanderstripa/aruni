$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$version=(Get-Content (Join-Path $repo 'chromium/VERSION') -Raw).Trim()
$parts=[regex]::Match($version,'^(\d+)\.(\d+)\.(\d+)$')
if(!$parts.Success){throw 'Invalid canonical Aruni version'}
if($env:BETA_VERSION -and $env:BETA_VERSION -cne $version){throw 'BETA_VERSION must match the canonical Aruni version'}
if($env:BETA_NUMBER -and $env:BETA_NUMBER -cne $parts.Groups[3].Value){throw 'BETA_NUMBER must match the canonical Aruni patch version'}
$version
