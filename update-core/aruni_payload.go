package main

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"regexp"
	"strings"
)

var chromiumRuntimeDirectory = regexp.MustCompile("^[0-9]{1,6}([.][0-9]{1,6}){3}$")

func allowedAruniPath(name string) bool {
	switch name {
	case "aruni-settings.exe", "chrome_proxy.exe", "aruni_adblock.dll",
		"aruni_home_speech.dll", "chromium-runtime-manifest.json":
		return true
	}
	root, child, hasParent := strings.Cut(name, "/")
	if !hasParent {
		return false
	}
	if chromiumRuntimeDirectory.MatchString(root) {
		return true
	}
	switch root {
	case "licenses":
		return true
	case "vpn":
		return strings.HasPrefix(child, "native-host/")
	case "ui":
		return child == "aruni-icon.ico" || strings.HasPrefix(child, "speech/")
	}
	return false
}

func verifyAruniRuntime(stage string, names []string) error {
	const manifestName = "chromium-runtime-manifest.json"
	manifest, err := os.Open(filepath.Join(stage, manifestName))
	if err != nil {
		return err
	}
	defer manifest.Close()
	const limit = 1 << 20
	raw, err := io.ReadAll(io.LimitReader(manifest, limit+1))
	if err != nil || len(raw) > limit {
		return fmt.Errorf("invalid Aruni runtime manifest size")
	}
	var runtime struct {
		Distribution string
		Files        []struct {
			Path   string
			SHA256 string
		}
	}
	if err = json.Unmarshal(raw, &runtime); err != nil ||
		!chromiumRuntimeDirectory.MatchString(runtime.Distribution) {
		return fmt.Errorf("invalid Aruni runtime manifest")
	}
	entries := make(map[string]bool, len(names))
	for _, name := range names {
		entries[name] = true
		if root, _, ok := strings.Cut(name, "/"); ok &&
			chromiumRuntimeDirectory.MatchString(root) && root != runtime.Distribution {
			return fmt.Errorf("unexpected Chromium runtime directory: %s", root)
		}
	}
	required := []string{"Aruni.exe", "UpdateCore.exe", "aruni-settings.exe",
		runtime.Distribution + "/chrome.dll", runtime.Distribution + "/icudtl.dat",
		runtime.Distribution + "/resources.pak", "vpn/native-host/AruniVpnHost.exe",
		"vpn/native-host/xray/xray.exe", "vpn/native-host/tsudoku/tsudoku.exe",
		"aruni_adblock.dll", "aruni_home_speech.dll", "ui/speech/ggml-tiny.bin"}
	for _, path := range required {
		if !entries[path] {
			return fmt.Errorf("Aruni update missing %s", path)
		}
	}
	delete(entries, manifestName)
	for _, entry := range runtime.Files {
		if !entries[entry.Path] {
			return fmt.Errorf("unmatched or duplicate manifest entry: %s", entry.Path)
		}
		delete(entries, entry.Path)
		f, err := os.Open(filepath.Join(stage, filepath.FromSlash(entry.Path)))
		if err != nil {
			return err
		}
		hash := sha256.New()
		_, readErr := io.Copy(hash, f)
		f.Close()
		if readErr != nil || hex.EncodeToString(hash.Sum(nil)) != entry.SHA256 {
			return fmt.Errorf("Aruni runtime checksum mismatch: %s", entry.Path)
		}
	}
	if len(entries) != 0 {
		return fmt.Errorf("Aruni package contains files without checksums")
	}
	return nil
}

const aruniOwnershipFile = "connect-installed-files.json"

type aruniOwnership struct {
	Product string   `json:"product"`
	Files   []string `json:"files"`
}

func stageAruniOwnership(root, stage string, names []string) error {
	file, err := os.Open(filepath.Join(root, aruniOwnershipFile))
	if err != nil {
		return fmt.Errorf("Aruni installation ownership: %w", err)
	}
	defer file.Close()
	const limit = 1 << 20
	data, err := io.ReadAll(io.LimitReader(file, limit+1))
	if err != nil || len(data) > limit {
		return fmt.Errorf("invalid Aruni installation ownership size")
	}
	var record aruniOwnership
	if err := json.Unmarshal(data, &record); err != nil || record.Product != "aruni-native" {
		return fmt.Errorf("invalid Aruni installation ownership")
	}
	owned := make(map[string]bool, len(record.Files)+len(names))
	for _, name := range record.Files {
		name = strings.ReplaceAll(name, "\\", "/")
		if !safeName(name) || strings.EqualFold(name, aruniOwnershipFile) {
			return fmt.Errorf("invalid owned Aruni file")
		}
		owned[strings.ToLower(name)] = true
	}
	for _, name := range names {
		key := strings.ToLower(name)
		if !owned[key] {
			record.Files = append(record.Files, name)
			owned[key] = true
		}
	}
	data, err = json.Marshal(record)
	if err != nil {
		return err
	}
	return os.WriteFile(filepath.Join(stage, aruniOwnershipFile), data, 0600)
}
