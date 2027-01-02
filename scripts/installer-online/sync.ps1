param([Parameter(Mandatory=$true)][string]$CoreRoot)
$ErrorActionPreference='Stop'
function Insert-Overlay([string]$Relative,[string]$Original,[string]$Replacement,[string]$Marker){
 $target=Join-Path $CoreRoot $Relative
 $source=Get-Content -LiteralPath $target -Raw
 if($source.Contains($Marker)){return}
 if(!$source.Contains($Original)){throw "Pinned installer source changed in $Relative"}
 Set-Content -LiteralPath $target -NoNewline -Encoding utf8NoBOM -Value $source.Replace($Original,$Replacement)
}
Insert-Overlay 'core/config.go' 'SystemTheme          string' @'
SystemLanguage       string `json:"systemLanguage,omitempty"`
	SystemTheme          string
'@ 'SystemLanguage'
Insert-Overlay 'core/host_windows.go' 'raw, _ := assets.ReadFile("web/index.html")' @'
entry := "web/index.html"
			if h.config.ID == "aruni-online" {
				entry = "web/aruni-online.html"
			}
			raw, _ := assets.ReadFile(entry)
'@ 'web/aruni-online.html'
Insert-Overlay 'core/host_windows.go' 'icon, _ := assets.ReadFile("web/assets/icon.png")' @'
icon, _ := assets.ReadFile("web/assets/icon.png")
	if h.config.ID == "aruni" || h.config.ID == "aruni-online" {
		icon, _ = assets.ReadFile("web/assets/aruni-brand.png")
	}
'@ 'web/assets/aruni-brand.png'
Insert-Overlay 'cmd/aruni/main_windows.go' 'a := aruni.New()' @'
a := aruni.New()
	if len(os.Args) > 1 && os.Args[1] == "--online-install" {
		if err := installFromOnline(a, os.Args[2:]); err != nil {
			fmt.Fprintln(os.Stderr, err)
			os.Exit(1)
		}
		return
	}
'@ 'installFromOnline(a,'
Insert-Overlay 'adapters/aruni/adapter_windows.go' 'func (a *Adapter) Install(o core.Options) error {' @'
func (a *Adapter) Install(o core.Options) error {
	unlock, err := lockInstallation()
	if err != nil {
		return err
	}
	defer unlock()
'@ 'lockInstallation()'
$online=Join-Path $CoreRoot 'cmd/aruni-online'
New-Item -ItemType Directory -Force $online | Out-Null
foreach($file in @('main_windows.go','download.go','download_test.go')){
 Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination (Join-Path $online $file) -Force
}
Copy-Item -LiteralPath (Join-Path $CoreRoot 'adapters/aruni/ribbon.png') -Destination (Join-Path $online 'ribbon.png') -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'offline_entry_windows.go.in') -Destination (Join-Path $CoreRoot 'cmd/aruni/online_install_windows.go') -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'lock_windows.go.in') -Destination (Join-Path $CoreRoot 'adapters/aruni/installation_lock_windows.go') -Force
foreach($file in @('aruni-online.html','aruni-online.js')){
 Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination (Join-Path $CoreRoot "core/web/$file") -Force
}
