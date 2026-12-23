package soulu

import (
	_ "embed"
	"encoding/base64"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"slices"
	"strconv"
	"strings"
	"syscall"
	"unicode/utf16"

	"connect-installer.local/core/core"
	"golang.org/x/sys/windows"
)

//go:embed uninstall_windows.ps1
var uninstallScript string

func launchUninstallScript(script string) *exec.Cmd {
	encoded := utf16.Encode([]rune("$ErrorActionPreference='Stop';" + script))
	command := make([]byte, len(encoded)*2)
	for i, unit := range encoded {
		command[2*i] = byte(unit)
		command[2*i+1] = byte(unit >> 8)
	}
	powershell := filepath.Join(os.Getenv("SystemRoot"), "System32", "WindowsPowerShell", "v1.0", "powershell.exe")
	cmd := exec.Command(powershell, "-NoProfile", "-NonInteractive", "-EncodedCommand", base64.StdEncoding.EncodeToString(command))
	cmd.SysProcAttr = &syscall.SysProcAttr{HideWindow: true}
	return cmd
}

// Encode path values separately from the PowerShell program. Even typographic
// quotation marks and newlines in a folder name must remain literal data.
func psPath(path string) string {
	return "([Text.Encoding]::UTF8.GetString([Convert]::FromBase64String('" +
		base64.StdEncoding.EncodeToString([]byte(path)) + "')))"
}

func (a *Adapter) Remove() error {
	self, err := os.Executable()
	if err != nil {
		return err
	}
	root, err := core.ValidateDir(filepath.Dir(self))
	if !strings.EqualFold(filepath.Base(self), "Uninstall Aruni.exe") {
		return fmt.Errorf("use the installed Aruni uninstaller")
	}
	if err != nil {
		return err
	}
	paths, dirs, marker, err := installationFiles(root, self)
	if err != nil {
		return err
	}
	target, err := core.OwnedPath(root, "Uninstall Aruni.exe")
	if err != nil {
		return err
	}
	local, err := windows.KnownFolderPath(windows.FOLDERID_LocalAppData, 0)
	if err != nil {
		return err
	}
	roaming, err := windows.KnownFolderPath(windows.FOLDERID_RoamingAppData, 0)
	if err != nil {
		return err
	}
	dataDirs := []string{
		filepath.Join(local, "Aruni"), filepath.Join(roaming, "Aruni"),
		filepath.Join(local, "AruniUpdate"),
		filepath.Join(local, "AruniChromium"), filepath.Join(roaming, "AruniChromium"),
		// Legacy profile roots from earlier product names.
		filepath.Join(local, "Sonect"), filepath.Join(roaming, "Sonect"),
		filepath.Join(local, "SonectUpdate"),
		filepath.Join(local, "SonectChromium"), filepath.Join(roaming, "SonectChromium"),
		filepath.Join(local, "Soulu"), filepath.Join(roaming, "Soulu"),
	}
	for _, dir := range dataDirs {
		if strings.EqualFold(root, dir) || strings.HasPrefix(strings.ToLower(root), strings.ToLower(dir)+string(os.PathSeparator)) ||
			strings.HasPrefix(strings.ToLower(dir), strings.ToLower(root)+string(os.PathSeparator)) {
			return fmt.Errorf("installation overlaps browser data: %s", dir)
		}
		if _, err := core.ValidateDir(dir); err != nil {
			return err
		}
	}
	script := "$root=" + psPath(root) + ";$update=" + psPath(filepath.Join(local, "AruniUpdate")) + ";$phase=1;" + uninstallScript
	if output, err := launchUninstallScript(script).CombinedOutput(); err != nil {
		return fmt.Errorf("Aruni integration cleanup failed: %w: %s", err, output)
	}
	for _, dir := range dataDirs {
		// Go's Windows RemoveAll removes directory reparse points as links.
		if err := os.RemoveAll(dir); err != nil {
			return fmt.Errorf("remove Aruni data: %w", err)
		}
	}
	if log, err := chromiumLog(root); err != nil {
		return err
	} else if log != "" {
		paths = append(paths, log)
	}
	for _, name := range []string{"Aruni", "AruniChromium"} {
		previous := filepath.Join(local, "Programs", name)
		if !strings.EqualFold(previous, root) {
			if err := removeLegacyRemainder(previous, root, dirs); err != nil {
				return err
			}
		}
	}
	for _, path := range paths {
		if err := removeAruniFile(path); err != nil {
			return err
		}
	}
	emptyDirs := make([]string, 0, len(dirs))
	for dir := range dirs {
		emptyDirs = append(emptyDirs, dir)
	}
	slices.SortFunc(emptyDirs, func(a, b string) int { return len(b) - len(a) })
	for _, dir := range emptyDirs {
		if err := os.Remove(dir); err != nil && !os.IsNotExist(err) && !errors.Is(err, windows.ERROR_DIR_NOT_EMPTY) {
			return err
		}
	}
	if output, err := launchUninstallScript("$root=" + psPath(root) + ";$phase=2;" + uninstallScript).CombinedOutput(); err != nil {
		return fmt.Errorf("Aruni registration cleanup failed: %w: %s", err, output)
	}
	viewCaches := []string{
		filepath.Join(roaming, "Aruni Setup"),
		filepath.Join(roaming, "Uninstall Aruni.exe"),
		filepath.Join(roaming, "Uninstall AruniChromium.exe"),
	}
	for _, dir := range viewCaches {
		if _, err := core.ValidateDir(dir); err != nil {
			return err
		}
	}
	a.cleanup = append([]string{root, target, marker}, viewCaches...)
	a.progress.Store(100)
	return nil
}

func installationFiles(root, self string) ([]string, map[string]bool, string, error) {
	marker, err := core.OwnedPath(root, core.ManifestName)
	if err != nil {
		return nil, nil, "", err
	}
	raw, err := os.ReadFile(marker)
	if err != nil {
		return nil, nil, "", err
	}
	var manifest core.FileManifest
	if err := json.Unmarshal(raw, &manifest); err != nil || manifest.Product != "aruni-native" ||
		!slices.Contains(manifest.Files, "Aruni.exe") {
		return nil, nil, "", fmt.Errorf("invalid Aruni ownership manifest")
	}
	paths := make([]string, 0, len(manifest.Files))
	dirs := map[string]bool{}
	for _, name := range append(manifest.Files, "Uninstall AruniChromium.exe") {
		path, err := core.OwnedPath(root, name)
		if err != nil {
			return nil, nil, "", err
		}
		if !strings.EqualFold(path, self) && !strings.EqualFold(filepath.Base(path), core.ManifestName) {
			paths = append(paths, path)
		}
		for dir := filepath.Dir(path); !strings.EqualFold(dir, root); dir = filepath.Dir(dir) {
			dirs[dir] = true
		}
	}
	return paths, dirs, marker, nil
}

var chromiumLogHeader = regexp.MustCompile(`(?m)^\[(?:[0-9]+:){0,2}[0-9]{4}/[0-9]{6}\.[0-9]+:(?:INFO|WARNING|ERROR|FATAL|VERBOSE[0-9]+):`)

func chromiumLog(root string) (string, error) {
	path, err := core.OwnedPath(root, "debug.log")
	if err != nil {
		return "", err
	}
	info, err := os.Lstat(path)
	if os.IsNotExist(err) {
		return "", nil
	}
	if err != nil || !info.Mode().IsRegular() {
		return "", err
	}
	file, err := os.Open(path)
	if err != nil {
		return "", err
	}
	defer file.Close()
	prefix, err := io.ReadAll(io.LimitReader(file, 64<<10))
	if err != nil || !chromiumLogHeader.Match(prefix) {
		return "", err
	}
	return path, nil
}

// Early native uninstallers removed their ownership manifest without pruning
// the runtime directories. Match the known layout before pruning these stubs.
func removeLegacyRemainder(previous, current string, currentDirs map[string]bool) error {
	if _, err := os.Lstat(previous); os.IsNotExist(err) {
		return nil
	} else if err != nil {
		return err
	}
	if _, err := core.ValidateDir(previous); err != nil {
		return nil
	}
	ownedDirs := map[string]bool{}
	for dir := range currentDirs {
		relative, err := filepath.Rel(current, dir)
		if err != nil {
			return err
		}
		ownedDirs[strings.ToLower(relative)] = true
	}
	found := map[string]bool{}
	var dirs []string
	var log string
	unknown := errors.New("unrecognized legacy installation contents")
	err := filepath.WalkDir(previous, func(path string, entry os.DirEntry, err error) error {
		if err != nil || path == previous {
			return err
		}
		relative, err := filepath.Rel(previous, path)
		if err != nil {
			return err
		}
		if _, err := core.OwnedPath(previous, relative); err != nil {
			return unknown
		}
		name := strings.ToLower(relative)
		if entry.IsDir() && ownedDirs[name] {
			dirs = append(dirs, path)
			found[name] = true
			return nil
		}
		if name == "debug.log" {
			log, err = chromiumLog(previous)
			if err != nil {
				return err
			}
			if log != "" {
				return nil
			}
		}
		return unknown
	})
	if errors.Is(err, unknown) || err == nil && (!found[`vpn\native-host`] || !found[`ui\speech`]) {
		return nil
	}
	if err != nil {
		return err
	}
	if log != "" {
		if err := removeAruniFile(log); err != nil {
			return err
		}
	}
	for i := len(dirs) - 1; i >= 0; i-- {
		if err := os.Remove(dirs[i]); err != nil && !os.IsNotExist(err) {
			return err
		}
	}
	return os.Remove(previous)
}

func removeAruniFile(path string) error {
	if err := os.Remove(path); err == nil || os.IsNotExist(err) {
		return nil
	} else if errors.Is(err, windows.ERROR_SHARING_VIOLATION) || errors.Is(err, windows.ERROR_LOCK_VIOLATION) {
		if scheduleErr := windows.MoveFileEx(windows.StringToUTF16Ptr(path), nil, windows.MOVEFILE_DELAY_UNTIL_REBOOT); scheduleErr == nil {
			return fmt.Errorf("restart Windows to remove %s, then retry uninstallation", path)
		}
		return err
	} else {
		return err
	}
}

// The installed executable is locked until the installer host exits. The
// cleanup command runs directly in PowerShell and leaves no script on disk.
func (a *Adapter) AfterRemoval() error {
	root, target, marker := a.cleanup[0], a.cleanup[1], a.cleanup[2]
	script := "$root=" + psPath(root) + ";$target=" + psPath(target) +
		";$marker=" + psPath(marker) + ";$parent=" + strconv.Itoa(os.Getpid()) + ";$viewCaches=@("
	for _, dir := range a.cleanup[3:] {
		script += psPath(dir) + ","
	}
	script = strings.TrimSuffix(script, ",") + ");" + cleanupScript
	cmd := launchUninstallScript(script)
	cmd.Dir = os.Getenv("SystemRoot")
	if err := cmd.Start(); err != nil {
		return err
	}
	return cmd.Process.Release()
}

const cleanupScript = `
function Remove-WebviewCache([string] $path) {
    $item = Get-Item -LiteralPath $path -Force
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
        if ($item.PSIsContainer) { [IO.Directory]::Delete($path) }
        else { [IO.File]::Delete($path) }
    } elseif ($item.PSIsContainer) {
        foreach ($child in Get-ChildItem -LiteralPath $path -Force) {
            Remove-WebviewCache $child.FullName
        }
        [IO.Directory]::Delete($path)
    } else {
        Remove-Item -LiteralPath $path -Force
    }
}

try {
    $process = Get-Process -Id $parent -ErrorAction SilentlyContinue
    if ($process -and !$process.WaitForExit(30000)) { throw 'Setup is still running.' }
    foreach ($cache in $viewCaches) {
        if ((Test-Path -LiteralPath $cache -PathType Container) -and
            (Test-Path -LiteralPath (Join-Path $cache 'EBWebView') -PathType Container)) {
            for ($attempt = 0; $attempt -lt 20; $attempt++) {
                try {
                    Remove-WebviewCache $cache
                    break
                } catch {
                    if ($attempt -eq 19) { throw }
                    Start-Sleep -Milliseconds 250
                }
            }
        }
    }
    for ($attempt = 0; $attempt -lt 20; $attempt++) {
        try {
            if ([IO.File]::Exists($target)) { Remove-Item -LiteralPath $target -Force }
            break
        } catch {
            if ($attempt -eq 19) { throw }
            Start-Sleep -Milliseconds 250
        }
    }
    Remove-Item -LiteralPath $marker -Force
    if (@(Get-ChildItem -LiteralPath $root -Force).Count -eq 0) {
        [IO.Directory]::Delete($root)
    }
} catch {
    $shell = New-Object -ComObject WScript.Shell
    [void]$shell.Popup("Не удалось завершить удаление Aruni. / Aruni removal could not finish." + [Environment]::NewLine + $_.Exception.Message, 0, "Aruni", 16)
    exit 1
}
`
