param([Parameter(Mandatory=$true)][string]$CoreRoot)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$version=(Get-Content (Join-Path $repo 'chromium/VERSION') -Raw).Trim()
if($version -notmatch '^\d+\.\d+\.\d+$'){throw 'Invalid canonical Aruni version'}
$chromium=(Get-Content (Join-Path $repo 'chromium/source-lock.json') -Raw | ConvertFrom-Json).chromium.version
if($chromium -notmatch '^\d+\.\d+\.\d+\.\d+$'){throw 'Invalid Chromium distribution version'}
$configPath=Join-Path $CoreRoot 'products/aruni.json'
if(!(Test-Path -LiteralPath $configPath)){throw "Pinned installer core is missing products/aruni.json"}
$config=Get-Content -LiteralPath $configPath -Raw | ConvertFrom-Json
$config.version=$version
$config.chromiumDistribution=$chromium
($config | ConvertTo-Json -Depth 8) + "`n" | Set-Content -LiteralPath $configPath -Encoding utf8NoBOM
