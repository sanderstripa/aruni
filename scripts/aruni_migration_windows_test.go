//go:build windows

package aruni

import (
	"os"
	"path/filepath"
	"testing"

	"connect-installer.local/core/core"
)

func TestInstallMigratesSonectProfileAndUninstallWipesIt(t *testing.T) {
	if os.Getenv("GITHUB_ACTIONS") != "true" || os.Getenv("CONNECT_INSTALLER_CI_TEST") != "1" {
		t.Skip("real installation test requires an explicitly enabled disposable GitHub runner")
	}
	local := os.Getenv("LOCALAPPDATA")
	if local == "" {
		t.Fatal("LOCALAPPDATA is required")
	}
	profile := filepath.Join(local, "Aruni")
	if _, err := os.Stat(profile); err == nil {
		t.Skip("migration fixture requires a clean Aruni profile folder")
	}
	legacy := filepath.Join(local, "Sonect")
	marker := filepath.Join(legacy, "User Data", "Bookmarks")
	if err := os.MkdirAll(filepath.Dir(marker), 0755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(marker, []byte("sonect-profile"), 0600); err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() {
		_ = os.RemoveAll(legacy)
		_ = os.RemoveAll(profile)
	})
	root := t.TempDir()
	adapter := New()
	if err := adapter.Install(core.Options{Path: root, Desktop: false, StartMenu: false, Language: "ru", Theme: "light"}); err != nil {
		t.Fatalf("install: %v", err)
	}
	got, err := os.ReadFile(filepath.Join(profile, "User Data", "Bookmarks"))
	if err != nil || string(got) != "sonect-profile" {
		t.Fatalf("Sonect profile was not migrated: %v %s", err, got)
	}
	if _, err := os.Stat(legacy); !os.IsNotExist(err) {
		t.Fatal("legacy Sonect profile remains after install")
	}
	if err := adapter.Install(core.Options{Path: root, Desktop: false, StartMenu: false, Language: "en", Theme: "dark"}); err != nil {
		t.Fatalf("reinstall: %v", err)
	}
	if _, err := os.Stat(filepath.Join(profile, "User Data", "Bookmarks")); err != nil {
		t.Fatal("reinstall removed the migrated profile", err)
	}
	if err := adapter.Remove(); err != nil {
		t.Fatalf("uninstall: %v", err)
	}
	if _, err := os.Stat(profile); !os.IsNotExist(err) {
		t.Fatal("uninstall kept the Aruni profile")
	}
	if _, err := os.Stat(filepath.Join(root, executableName)); !os.IsNotExist(err) {
		t.Fatal("uninstall left Aruni.exe behind")
	}
}
