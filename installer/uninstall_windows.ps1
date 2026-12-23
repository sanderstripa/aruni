if ($phase -eq 1) {
    # Limit process shutdown to paths installed by Aruni or controlled by its updater.
    $owned = @(
        'Aruni.exe',
        'aruni-settings.exe',
        'chrome_proxy.exe',
        'vpn\native-host\AruniVpnHost.exe',
        'vpn\native-host\xray\xray.exe',
        'vpn\native-host\sudoku\sudoku.exe'
    ) | ForEach-Object { Join-Path $root $_ }
    function IsOwnedProcess($path) {
        if (!$path) { return $false }
        if ($owned -contains $path) { return $true }
        $parent = [IO.Path]::GetDirectoryName($path)
        $name = [IO.Path]::GetFileName($path)
        return ($parent -eq $update -and $name -match '^Aruni-\d+\.\d+\.\d+-Preview-Release-x64\.exe$') -or
            ($name -eq 'handoff.exe' -and [IO.Path]::GetDirectoryName($parent) -eq $update -and
                [IO.Path]::GetFileName($parent).StartsWith('handoff-'))
    }
    $running = @(Get-CimInstance Win32_Process | Where-Object { IsOwnedProcess $_.ExecutablePath })
    foreach ($item in $running) {
        $process = Get-Process -Id $item.ProcessId -ErrorAction SilentlyContinue
        if ($process -and !$process.HasExited -and $process.Path -eq $item.ExecutablePath) {
            [void]$process.CloseMainWindow()
        }
    }
    foreach ($item in $running) {
        $process = Get-Process -Id $item.ProcessId -ErrorAction SilentlyContinue
        if ($process -and !$process.HasExited -and $process.Path -eq $item.ExecutablePath -and !$process.WaitForExit(2000)) {
            $process.Kill()
            if (!$process.WaitForExit(5000)) { throw "Aruni process is still running: $($item.ExecutablePath)" }
        }
    }

    if (@(Get-CimInstance Win32_Process | Where-Object { IsOwnedProcess $_.ExecutablePath }).Count) {
        throw 'Aruni restarted during removal. Close it and retry.'
    }

    # Resolve redirected folders using Windows rather than assuming a profile path.
    $shell = New-Object -ComObject WScript.Shell
    $shortcutRoots = @('DesktopDirectory','CommonDesktopDirectory','StartMenu','CommonStartMenu','Programs','CommonPrograms',
        'Startup','CommonStartup') | ForEach-Object { [Environment]::GetFolderPath($_) }
    $appData = [Environment]::GetFolderPath('ApplicationData')
    if ($appData) {
        $shortcutRoots += Join-Path $appData 'Microsoft\Internet Explorer\Quick Launch\User Pinned\TaskBar'
    }
    foreach ($folder in ($shortcutRoots | Where-Object { $_ } | Select-Object -Unique)) {
        if (!(Test-Path -LiteralPath $folder -PathType Container)) { continue }
        $browserTargets = @((Join-Path $root 'Aruni.exe'), (Join-Path $root 'chrome_proxy.exe'))
        foreach ($relative in @('', 'Aruni Preview', 'AruniChromium')) {
            $parent = if ($relative) { Join-Path $folder $relative } else { $folder }
            if (!(Test-Path -LiteralPath $parent -PathType Container)) { continue }
            if ((Get-Item -LiteralPath $parent -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
            foreach ($link in Get-ChildItem -LiteralPath $parent -Force -File -Filter '*.lnk') {
                if ($link.Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
                if ($browserTargets -contains $shell.CreateShortcut($link.FullName).TargetPath) {
                    Remove-Item -LiteralPath $link.FullName -Force
                }
            }
            if ($relative -and @(Get-ChildItem -LiteralPath $parent -Force).Count -eq 0) {
                [IO.Directory]::Delete($parent)
            }
        }
    }

    return
}

# These are the product identifiers emitted by the installer and onboarding.
foreach ($view in @('Registry32','Registry64')) {
    foreach ($hive in @('CurrentUser','LocalMachine','Users')) {
        $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey($hive, $view)
        try {
            $prefixes = @('')
            if ($hive -eq 'Users') {
                $prefixes = @($base.GetSubKeyNames() | Where-Object { $_ -match '^S-1-5-21-(?:\d+-){3}\d+$' } |
                    ForEach-Object { "$_\" })
            }
            foreach ($prefix in $prefixes) {
                $product = 'Software\AruniChromium'.TrimStart('\')
                $uninstall = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\AruniChromium'
                # A registration for another installation remains associated
                # with that installation and can be removed from its own setup.
                $key = $base.OpenSubKey($prefix + $product)
                $path = if ($key) { try { $key.GetValue('InstallDir') } finally { $key.Dispose() } }
                if ($path -and $path -ne $root) { continue }
                $key = $base.OpenSubKey($prefix + $uninstall)
                $path = if ($key) { try { $key.GetValue('InstallLocation') } finally { $key.Dispose() } }
                if ($path -and $path -ne $root) { continue }
                foreach ($relative in @($product, $uninstall, 'Software\Classes\AruniChromium.Url')) {
                    if ($key = $base.OpenSubKey($prefix + $relative)) {
                        $key.Dispose()
                        $base.DeleteSubKeyTree($prefix + $relative, $false)
                    }
                }
                foreach ($runPath in @('Software\Microsoft\Windows\CurrentVersion\Run',
                    'Software\Microsoft\Windows\CurrentVersion\RunOnce')) {
                    $run = $base.OpenSubKey($prefix + $runPath)
                    if (!$run) { continue }
                    try {
                        $names = @(foreach ($name in $run.GetValueNames()) {
                            $command = $run.GetValue($name)
                            if ($command -isnot [string]) { continue }
                            foreach ($exe in @('Aruni.exe','chrome_proxy.exe')) {
                                $target = Join-Path $root $exe
                                $quoted = '"' + $target + '"'
                                if ($command -eq $target -or $command -eq $quoted -or
                                    $command.StartsWith($target + ' ', [StringComparison]::OrdinalIgnoreCase) -or
                                    $command.StartsWith($quoted + ' ', [StringComparison]::OrdinalIgnoreCase)) {
                                    $name
                                    break
                                }
                            }
                        })
                    } finally { $run.Dispose() }
                    if ($names.Count) {
                        $run = $base.OpenSubKey($prefix + $runPath, $true)
                        try { foreach ($name in $names) { $run.DeleteValue($name, $false) } }
                        finally { $run.Dispose() }
                    }
                }
                $registered = $prefix + 'Software\RegisteredApplications'
                $key = $base.OpenSubKey($registered)
                if ($key) {
                    try { $value = $key.GetValue('AruniChromium') } finally { $key.Dispose() }
                    if ($value -eq 'Software\AruniChromium\Capabilities') {
                        $key = $base.OpenSubKey($registered, $true)
                        try { $key.DeleteValue('AruniChromium', $false) } finally { $key.Dispose() }
                    }
                }
            }
        } finally { $base.Dispose() }
    }
}
