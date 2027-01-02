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
$themePath=Join-Path $CoreRoot 'core/web/aruni-theme.css'
$theme=Get-Content -LiteralPath $themePath -Raw
$branding=Get-Content -LiteralPath (Join-Path $PSScriptRoot 'aruni-installer-branding.css') -Raw
$marker='/* Aruni release branding */'
$previous=$theme.IndexOf($marker,[StringComparison]::Ordinal)
if($previous -ge 0){$theme=$theme.Substring(0,$previous)}
Set-Content -LiteralPath $themePath -Encoding utf8NoBOM -NoNewline -Value ($theme.TrimEnd()+"`n`n$marker`n"+$branding)
Copy-Item -LiteralPath (Join-Path $repo 'ui/aruni-icon-new.png') -Destination (Join-Path $CoreRoot 'core/web/assets/aruni-brand.png') -Force
& (Join-Path $PSScriptRoot 'installer-online/sync.ps1') -CoreRoot $CoreRoot
$reviewPath=Join-Path $CoreRoot 'ui-review.cjs'
if(Test-Path -LiteralPath $reviewPath){
 $review=Get-Content -LiteralPath $reviewPath -Raw
 $review=[regex]::Replace($review,'aruni:\{id:''aruni'',name:''Aruni'',version:''[^'']+''\}',"aruni:{id:'aruni',name:'Aruni',version:'$version'}")
 $review=[regex]::Replace($review,'Версия \d+\.\d+\.\d+ Preview',"Версия $version Preview")
 $review=$review.Replace("page.locator('#languageEyebrow').click()", "page.locator(id==='aruni'?'#languageStep h1':'#languageEyebrow').click()")
 $review=$review.Replace("backgroundColor),theme==='light'?'rgb(252, 252, 253)'", "backgroundColor),theme==='light'?(id==='aruni'?'rgb(248, 251, 254)':'rgb(252, 252, 253)')")
 Set-Content -LiteralPath $reviewPath -Value $review -Encoding utf8NoBOM -NoNewline
}
