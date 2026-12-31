package main

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"os"
	"path/filepath"
	"testing"
)

func TestAruniPayloadPaths(t *testing.T) {
	for _, path := range []string{"Aruni.exe", "UpdateCore.exe", "160.0.8195.45/chrome.dll",
		"160.0.8195.45/locales/ru.pak", "ui/speech/ggml-tiny.bin", "vpn/native-host/tsudoku/tsudoku.exe"} {
		if !safeName(path) || !allowed("Aruni", path) {
			t.Errorf("rejected package path %q", path)
		}
	}
	for _, path := range []string{"Uninstall Aruni.exe", "Default/Preferences", "vpn/custom/config.json",
		"ui/data.json", "160.0.8195.45/../Aruni.exe", "vpn/native-host/a.exe:stream"} {
		if safeName(path) && allowed("Aruni", path) {
			t.Errorf("accepted unexpected package path %q", path)
		}
	}
}

func TestVerifyAruniRuntimeRejectsChangedOrUnlistedFiles(t *testing.T) {
	const distribution = "160.0.8195.45"
	names := []string{"Aruni.exe", "UpdateCore.exe", "aruni-settings.exe",
		distribution + "/chrome.dll", distribution + "/icudtl.dat",
		distribution + "/resources.pak", "vpn/native-host/AruniVpnHost.exe",
		"vpn/native-host/xray/xray.exe", "vpn/native-host/tsudoku/tsudoku.exe",
		"aruni_adblock.dll", "aruni_home_speech.dll", "ui/speech/ggml-tiny.bin"}
	stage := t.TempDir()
	data := []byte("fixture")
	digest := sha256.Sum256(data)
	var entries []map[string]string
	for _, name := range names {
		path := filepath.Join(stage, filepath.FromSlash(name))
		if err := os.MkdirAll(filepath.Dir(path), 0700); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(path, data, 0600); err != nil {
			t.Fatal(err)
		}
		entries = append(entries, map[string]string{"path": name, "sha256": hex.EncodeToString(digest[:])})
	}
	manifest, err := json.Marshal(map[string]any{"distribution": distribution, "files": entries})
	if err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(stage, "chromium-runtime-manifest.json"), manifest, 0600); err != nil {
		t.Fatal(err)
	}
	names = append(names, "chromium-runtime-manifest.json")
	if err := verifyAruniRuntime(stage, names); err != nil {
		t.Fatal(err)
	}
	if err := verifyAruniRuntime(stage, append(names, "chrome_proxy.exe")); err == nil {
		t.Fatal("accepted unlisted executable")
	}
	if err := os.WriteFile(filepath.Join(stage, "Aruni.exe"), []byte("changed"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := verifyAruniRuntime(stage, names); err == nil {
		t.Fatal("accepted changed executable")
	}
}
