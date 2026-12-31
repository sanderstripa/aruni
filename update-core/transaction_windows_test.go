package main

import (
	"encoding/json"
	"os"
	"path/filepath"
	"slices"
	"testing"
)

func TestTransaction(t *testing.T) {
	product = "Screenshot"
	root := t.TempDir()
	tx := filepath.Join(root, ".update-core-transaction")
	stage := filepath.Join(tx, "stage")
	if e := os.MkdirAll(stage, 0700); e != nil {
		t.Fatal(e)
	}
	write := func(p, s string) {
		if e := os.WriteFile(p, []byte(s), 0600); e != nil {
			t.Fatal(e)
		}
	}
	write(filepath.Join(root, "Screenshot.exe"), "before")
	write(filepath.Join(root, "user-data.txt"), "preserve")
	write(filepath.Join(stage, "Screenshot.exe"), "after")
	write(filepath.Join(stage, "UpdateCore.exe"), "added")
	j, e := prepare(root, tx, stage, []string{"Screenshot.exe", "UpdateCore.exe"}, "2.0.2")
	if e != nil {
		t.Fatal(e)
	}
	if e = apply(root, stage, j); e != nil {
		t.Fatal(e)
	}
	if b, _ := os.ReadFile(filepath.Join(root, "Screenshot.exe")); string(b) != "after" {
		t.Fatal("replace failed")
	}
	if e = restore(root, tx, j); e != nil {
		t.Fatal(e)
	}
	if b, _ := os.ReadFile(filepath.Join(root, "Screenshot.exe")); string(b) != "before" {
		t.Fatal("restore failed")
	}
	if b, _ := os.ReadFile(filepath.Join(root, "user-data.txt")); string(b) != "preserve" {
		t.Fatal("data changed")
	}
	if _, e = os.Stat(filepath.Join(root, "UpdateCore.exe")); !os.IsNotExist(e) {
		t.Fatal("new file not rolled back")
	}
}

func TestInlineProtocolVersion(t *testing.T) {
	if got := packVersion("2.0.3"); got != uintptr(2)<<32|3 {
		t.Fatalf("encoded version: %x", got)
	}
	if packVersion("bad") != 0 || packVersion("1.65536.0") != 0 {
		t.Fatal("invalid version accepted")
	}
	product = "Screenshot"
	if actionName(123) != `Local\SanderStripa.UpdateAction.Screenshot.123` {
		t.Fatal("action event name mismatch")
	}
}

func TestAruniTransactionRestoresOwnershipAndProfile(t *testing.T) {
	oldProduct := product
	product = "Aruni"
	t.Cleanup(func() { product = oldProduct })
	root := t.TempDir()
	tx := filepath.Join(root, ".update-core-transaction")
	stage := filepath.Join(tx, "stage")
	if err := os.MkdirAll(stage, 0700); err != nil {
		t.Fatal(err)
	}
	before := "{\"product\":\"aruni-native\",\"files\":[\"Aruni.exe\",\"160.0.8195.45/chrome.dll\"]}"
	for path, data := range map[string]string{
		filepath.Join(root, aruniOwnershipFile): before,
		filepath.Join(root, "Aruni.exe"):        "previous",
		filepath.Join(root, "user-data.txt"):    "keep",
		filepath.Join(stage, "Aruni.exe"):       "new",
		filepath.Join(stage, "UpdateCore.exe"):  "new helper",
	} {
		if err := os.WriteFile(path, []byte(data), 0600); err != nil {
			t.Fatal(err)
		}
	}
	names := []string{"Aruni.exe", "UpdateCore.exe"}
	if err := stageAruniOwnership(root, stage, names); err != nil {
		t.Fatal(err)
	}
	j, err := prepare(root, tx, stage, append(names, aruniOwnershipFile), "2.0.8")
	if err != nil {
		t.Fatal(err)
	}
	if err := apply(root, stage, j); err != nil {
		t.Fatal(err)
	}
	raw, err := os.ReadFile(filepath.Join(root, aruniOwnershipFile))
	var updated aruniOwnership
	if err != nil || json.Unmarshal(raw, &updated) != nil ||
		!slices.Contains(updated.Files, "UpdateCore.exe") ||
		!slices.Contains(updated.Files, "160.0.8195.45/chrome.dll") {
		t.Fatal("ownership was not extended safely")
	}
	if err := restore(root, tx, j); err != nil {
		t.Fatal(err)
	}
	for name, expected := range map[string]string{aruniOwnershipFile: before, "Aruni.exe": "previous", "user-data.txt": "keep"} {
		raw, err := os.ReadFile(filepath.Join(root, name))
		if err != nil || string(raw) != expected {
			t.Fatalf("rollback did not restore %s", name)
		}
	}
	if _, err := os.Stat(filepath.Join(root, "UpdateCore.exe")); !os.IsNotExist(err) {
		t.Fatal("rollback left the new updater behind")
	}
}

func TestAruniPackagedZipCommitsAndRollsBack(t *testing.T) {
	archive := os.Getenv("ARUNI_TEST_UPDATE_ZIP")
	if archive == "" {
		t.Skip("set ARUNI_TEST_UPDATE_ZIP to a packaged Aruni release")
	}
	oldProduct := product
	product = "Aruni"
	t.Cleanup(func() { product = oldProduct })
	root := t.TempDir()
	tx := filepath.Join(root, ".update-core-transaction")
	stage := filepath.Join(tx, "stage")
	if err := os.MkdirAll(stage, 0700); err != nil {
		t.Fatal(err)
	}
	names, err := unpack(product, archive, stage)
	if err != nil {
		t.Fatal(err)
	}
	version, err := fileVersion(filepath.Join(stage, "Aruni.exe"))
	if err != nil || version != "2.0.8" {
		t.Fatalf("unexpected packaged version %q: %v", version, err)
	}
	settings := filepath.Join(root, "profile-sentinel")
	previousExe := filepath.Join(root, "Aruni.exe")
	for path, content := range map[string]string{
		previousExe:                             "previous executable",
		filepath.Join(root, aruniOwnershipFile): `{"product":"aruni-native","files":["Aruni.exe"]}`,
		settings:                                "unlisted profile data",
	} {
		if err := os.WriteFile(path, []byte(content), 0600); err != nil {
			t.Fatal(err)
		}
	}
	if err := stageAruniOwnership(root, stage, names); err != nil {
		t.Fatal(err)
	}
	j, err := prepare(root, tx, stage, append(names, aruniOwnershipFile), version)
	if err != nil {
		t.Fatal(err)
	}
	if err := apply(root, stage, j); err != nil {
		t.Fatal(err)
	}
	if got, err := fileVersion(previousExe); err != nil || got != version {
		t.Fatalf("new version not installed: %q, %v", got, err)
	}
	marker := filepath.Join(tx, "committed")
	if err := writeJournal(marker, j); err != nil {
		t.Fatal(err)
	}
	if err := writeJournal(marker, journal{Version: "bad"}); err == nil {
		t.Fatal("existing commit marker was overwritten")
	}
	raw, err := os.ReadFile(marker)
	var committed journal
	if err != nil || json.Unmarshal(raw, &committed) != nil ||
		committed.Version != version || len(committed.Entries) != len(j.Entries) {
		t.Fatal("invalid committed marker")
	}
	if err := restore(root, tx, j); err != nil {
		t.Fatal(err)
	}
	for path, expected := range map[string]string{
		previousExe:                             "previous executable",
		filepath.Join(root, aruniOwnershipFile): `{"product":"aruni-native","files":["Aruni.exe"]}`,
		settings:                                "unlisted profile data",
	} {
		got, err := os.ReadFile(path)
		if err != nil || string(got) != expected {
			t.Fatalf("rollback changed %s: %v", path, err)
		}
	}
	if _, err := os.Stat(filepath.Join(root, "UpdateCore.exe")); !os.IsNotExist(err) {
		t.Fatal("rollback retained new update helper")
	}
}
