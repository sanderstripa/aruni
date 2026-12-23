param(
 [Parameter(Mandatory=$true)][string]$Directory,
 [string[]]$Files
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath $Directory).Path
if(!$Files -or $Files.Count -eq 0){
 $Files=@(Get-ChildItem -LiteralPath $root -File | Where-Object { $_.Name -ne 'SHA256SUMS' -and $_.Name -ne 'SHA256SUMS.txt' } | ForEach-Object { $_.FullName })
}
$lines=foreach($file in $Files){
 $path=(Resolve-Path -LiteralPath $file).Path
 if(!([IO.Path]::GetFullPath($path).StartsWith($root, [StringComparison]::OrdinalIgnoreCase))){throw "Checksum input is outside the output directory: $path"}
 "$((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant())  $([IO.Path]::GetFileName($path))"
}
$target=Join-Path $root 'SHA256SUMS'
$lines | Set-Content -LiteralPath $target -Encoding ascii
Get-Content -LiteralPath $target
