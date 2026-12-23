package soulu

import (
	"encoding/json"
	"os"
	"path/filepath"
	"slices"
	"testing"

	"connect-installer.local/core/core"
)

func TestInstallationFilesUsesOwnershipManifest(t *testing.T) {
	root := t.TempDir()
	writeManifest := func(product string, files ...string) {
		t.Helper()
		raw, err := json.Marshal(core.FileManifest{Product: product, Files: files})
		if err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(filepath.Join(root, core.ManifestName), raw, 0600); err != nil {
			t.Fatal(err)
		}
	}
	self := filepath.Join(root, "Uninstall Aruni.exe")
	foreign := filepath.Join(root, "notes.txt")
	if err := os.WriteFile(foreign, []byte("unrelated"), 0600); err != nil {
		t.Fatal(err)
	}
	writeManifest("aruni-native", "Aruni.exe", "vpn/native-host/xray/xray.exe", "Uninstall Aruni.exe")
	files, dirs, marker, err := installationFiles(root, self)
	if err != nil {
		t.Fatal(err)
	}
	if !slices.Contains(files, filepath.Join(root, "Aruni.exe")) ||
		slices.Contains(files, self) || slices.Contains(files, foreign) || slices.Contains(files, marker) {
		t.Fatalf("unexpected removal plan: %v", files)
	}
	if !dirs[filepath.Join(root, "vpn", "native-host", "xray")] || dirs[root] {
		t.Fatalf("unexpected directory plan: %v", dirs)
	}
	writeManifest("aruni-native", "Aruni.exe", "../another-app.exe")
	if _, _, _, err := installationFiles(root, self); err == nil {
		t.Fatal("accepted a path outside the installation")
	}
	writeManifest("another-product", "Aruni.exe")
	if _, _, _, err := installationFiles(root, self); err == nil {
		t.Fatal("accepted another product's manifest")
	}
}

func TestRemoveAruniFileCanBeRetried(t *testing.T) {
	path := filepath.Join(t.TempDir(), "owned")
	if err := os.WriteFile(path, []byte("owned"), 0600); err != nil {
		t.Fatal(err)
	}
	for i := 0; i < 2; i++ {
		if err := removeAruniFile(path); err != nil {
			t.Fatal(err)
		}
	}
	if _, err := os.Stat(path); !os.IsNotExist(err) {
		t.Fatalf("file still present: %v", err)
	}
}

func TestUninstallPowerShellParsesAndPreservesLiteralPaths(t *testing.T) {
	path := "C:\\Aruni's “Preview”; folder"
	script := "$null={" + uninstallScript + "};" +
		"$null={" + cleanupScript + "};" +
		"[Console]::OutputEncoding=[Text.Encoding]::UTF8;" +
		"[Console]::Write(" + psPath(path) + ")"
	output, err := launchUninstallScript(script).CombinedOutput()
	if err != nil || string(output) != path {
		t.Fatalf("PowerShell validation failed: %v: %s", err, output)
	}
}

func TestRemoveLegacyRemainderRequiresKnownLayout(t *testing.T) {
	root := t.TempDir()
	current := filepath.Join(root, "current")
	previous := filepath.Join(root, "previous")
	dirs := map[string]bool{}
	for _, relative := range []string{"vpn", "vpn/native-host", "ui", "ui/speech"} {
		dirs[filepath.Join(current, relative)] = true
		if err := os.MkdirAll(filepath.Join(previous, relative), 0755); err != nil {
			t.Fatal(err)
		}
	}
	log := filepath.Join(previous, "debug.log")
	foreign := filepath.Join(previous, "notes.txt")
	for path, data := range map[string]string{
		foreign: "unrelated",
		log:     "[1212/031233.142:ERROR:browser.cc(1)] message",
	} {
		if err := os.WriteFile(path, []byte(data), 0600); err != nil {
			t.Fatal(err)
		}
	}
	if err := removeLegacyRemainder(previous, current, dirs); err != nil {
		t.Fatal(err)
	}
	if _, err := os.Stat(foreign); err != nil {
		t.Fatalf("foreign file changed: %v", err)
	}
	if _, err := os.Stat(log); err != nil {
		t.Fatalf("legacy tree was changed despite a foreign file: %v", err)
	}
	if err := os.Remove(foreign); err != nil {
		t.Fatal(err)
	}
	if err := removeLegacyRemainder(previous, current, dirs); err != nil {
		t.Fatal(err)
	}
	if _, err := os.Stat(previous); !os.IsNotExist(err) {
		t.Fatalf("confirmed legacy tree remains: %v", err)
	}
}
