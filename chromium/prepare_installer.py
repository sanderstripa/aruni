"""Prepare a dedicated checkout of the pinned Aruni installer for Chromium."""

import argparse
import json
from pathlib import Path
import subprocess

from prepare_source import replace_once


HERE = Path(__file__).resolve().parent
ROOT = HERE.parent


def prepare(checkout: Path) -> None:
    pin = json.loads((ROOT / "installer-core.json").read_text())
    revision = subprocess.check_output(
        ["git", "-C", str(checkout), "rev-parse", "HEAD"], text=True
    ).strip()
    if revision != pin["commit"]:
        raise ValueError("Installer checkout does not match the pinned revision")
    changes = subprocess.check_output(
        ["git", "-C", str(checkout), "status", "--porcelain", "--", pin["path"]],
        text=True,
    )
    if changes:
        raise ValueError("Use a dedicated clean installer checkout")

    core = checkout / pin["path"]
    adapter = core / "adapters/soulu"
    web = core / "core/web"
    chromium = json.loads((HERE / "source-lock.json").read_text())["chromium"]
    version = (HERE / "VERSION").read_text().strip()
    executable = "Aruni.exe"
    product_key = "AruniChromium"
    # User-visible uninstaller file name (r5 and earlier used the internal id).
    uninstaller = "Uninstall Aruni.exe"
    writes = {}

    file = adapter / "adapter_windows.go"
    source = file.read_text(encoding="utf-8")
    source = source.replace("Uninstall Soulu.exe", uninstaller)
    source = source.replace("Soulu.exe", executable).replace("Soulu", product_key)
    source = source.replace("soulu-icon", "aruni-icon")
    source = source.replace("verified CEF", "verified Chromium")
    source = source.replace("cef-runtime-manifest.json", "chromium-runtime-manifest.json")
    source = source.replace("verifyCEF", "verifyChromium").replace("CEF", "Chromium")
    source = replace_once(source, "154.0.33+ga03e714+chromium-154.0.8037.94", chromium["version"])
    source = replace_once(source, '\t\tDistribution string `json:"distribution"`',
                          '\t\tDistribution string `json:"distribution"`\n'
                          '\t\tAruniVersion string `json:"aruniVersion"`')
    source = replace_once(source, " || len(m.Files) < 5 {",
                          ' || m.AruniVersion != products.Version("soulu") || len(m.Files) != len(entries)-1 {')
    source = replace_once(source, "\tfor _, item := range m.Files {", """\tfor _, name := range []string{
		"Aruni.exe", m.Distribution + "/chrome.dll", m.Distribution + "/icudtl.dat",
		m.Distribution + "/resources.pak", "vpn/native-host/AruniVpnHost.exe", "aruni_adblock.dll",
		"aruni_home_speech.dll", "ui/speech/ggml-tiny.bin",
	} {
		found := false
		for _, item := range m.Files {
			if item.Path == name {
				found = true
				break
			}
		}
		if !found {
			return fmt.Errorf("Chromium runtime is missing %s", name)
		}
	}
	for name := range entries {
		if strings.EqualFold(filepath.Base(name), "libcef.dll") {
			return fmt.Errorf("unexpected library in Chromium payload")
		}
	}
	for _, item := range m.Files {""")
    source = source.replace('core.Unpack(raw, dir, "soulu",', 'core.Unpack(raw, dir, "aruni-native",')
    source = source.replace('core.RemoveOwned(a.dir, "soulu",', 'core.RemoveOwned(a.dir, "aruni-native",')
    source = replace_once(source, "\tif d == profile || strings.HasPrefix(d, profile+string(os.PathSeparator)) {",
                          """\tlegacyProfile := strings.ToLower(filepath.Join(os.Getenv("LOCALAPPDATA"), "Aruni"))
	// 1.0.89: Programs/Aruni is now this browser's own folder; the data
	// folder LOCALAPPDATA/Aruni must never be an install target.
	if d == legacyProfile || strings.HasPrefix(d, legacyProfile+string(os.PathSeparator)) ||
		d == profile || strings.HasPrefix(d, profile+string(os.PathSeparator)) {""")
    source = source.replace(f'"DisplayName": "{product_key}"',
                            '"DisplayName": "Aruni " + products.Version("soulu") + " Preview"')
    source = source.replace(f'"Publisher": "{product_key}"', '"Publisher": "Aruni"')
    source = source.replace(f'"ApplicationName": "{product_key}"', '"ApplicationName": "Aruni Preview"')
    # --- Oki 2026-12-05 r3 ---
    # Chromium's AppContainer/LPAC sandboxed processes must be able to read the
    # install folder (Chrome's own setup grants the same). Without it the
    # sandbox DCHECKs "cannot access executable" and Aruni.exe exits at start.
    unpack = '\tif err = core.Unpack(raw, dir, "aruni-native", "Aruni.exe", func(p int) { a.progress.Store(int32(p)) }); err != nil {\n\t\treturn err\n\t}\n'
    source = replace_once(source, unpack, unpack +
        "\tif err = core.PowerShell(`& icacls.exe ` + core.QuotePS(dir) + ` /grant '*S-1-15-2-1:(OI)(CI)(RX)' '*S-1-15-2-2:(OI)(CI)(RX)' | Out-Null; if($LASTEXITCODE -ne 0){throw 'icacls failed'}`); err != nil {\n"
        "\t\treturn fmt.Errorf(\"grant sandbox read access: %w\", err)\n\t}\n"
        "\tif local := os.Getenv(\"LOCALAPPDATA\"); local != \"\" {\n"
        "\t\taruniData := filepath.Join(local, \"Aruni\")\n"
        "\t\tif _, err = os.Stat(aruniData); os.IsNotExist(err) {\n"
        "\t\t\tfor _, legacy := range []string{\"Sonect\", \"Soulu\"} {\n"
        "\t\t\t\tlegacyData := filepath.Join(local, legacy)\n"
        "\t\t\t\tif _, statErr := os.Stat(legacyData); statErr == nil {\n"
        "\t\t\t\t\t_ = os.Rename(legacyData, aruniData)\n"
        "\t\t\t\t\tbreak\n"
        "\t\t\t\t}\n"
        "\t\t\t}\n"
        "\t\t}\n"
        "\t}\n")
    # User-visible names: no "Chromium". Internal ids (registry keys, ProgID,
    # profile folder) stay AruniChromium so r2 upgrades in place.
    display = "Aruni Preview"
    source = replace_once(source, '\tdir := filepath.Join(os.Getenv("LOCALAPPDATA"), "Programs", "AruniChromium")',
                          '\tdir := filepath.Join(os.Getenv("LOCALAPPDATA"), "Programs", "Aruni")')
    source = replace_once(source, "existing AruniChromium installation", f"existing {display} installation")
    source = replace_once(source, '\tif err = core.Shortcuts("AruniChromium", dir,',
        '\t_ = core.Shortcuts("AruniChromium", dir, "Aruni.exe", "ui/aruni-icon.ico", "", false, false)\n'
        f'\tif err = core.Shortcuts("{display}", dir,')
    source = replace_once(source, '\tif err := core.Shortcuts("AruniChromium", a.dir, "Aruni.exe", "ui/aruni-icon.ico", "", false, false); err != nil {',
        '\t_ = core.Shortcuts("AruniChromium", a.dir, "Aruni.exe", "ui/aruni-icon.ico", "", false, false)\n'
        f'\tif err := core.Shortcuts("{display}", a.dir, "Aruni.exe", "ui/aruni-icon.ico", "", false, false); err != nil {{')
    source = replace_once(source, '"AruniChromium Web Link"', f'"{display} Web Link"')
    source = replace_once(source, '"AruniChromium browser"', '"Aruni browser"')
    write_uninstaller = f'\tif err = core.AtomicWrite(filepath.Join(dir, "{uninstaller}"), data); err != nil {{\n\t\treturn err\n\t}}\n'
    source = replace_once(source, write_uninstaller, write_uninstaller +
        '\t_ = os.Remove(filepath.Join(dir, "Uninstall AruniChromium.exe")) // r5 and earlier\n')
    source = replace_once(source, "\tinstalled bool", "\tinstalled bool\n\tupdateStage string")
    shortcut_start = source.index('\t_ = core.Shortcuts("AruniChromium", dir,')
    shortcut_end = source.index("\tif err = setReg(uninstallKey", shortcut_start)
    source = (source[:shortcut_start] + "\tif a.updateStage == \"\" {\n"
              + "".join("\t" + line for line in source[shortcut_start:shortcut_end].splitlines(keepends=True))
              + "\t}\n" + source[shortcut_end:])
    source = replace_once(source, "func verifyChromium(raw []byte) error {",
                          """func verifyChromium(raw []byte) error { return verifyRuntime(raw, "") }

func verifyRuntime(raw []byte, stage string) error {""")
    source = replace_once(source, "\t\tr, e := f.Open()", """\t\tvar r io.ReadCloser
        var e error
        if stage == "" {
            r, e = f.Open()
        } else {
            var path string
            path, e = core.OwnedPath(stage, item.Path)
            if e == nil {
                r, e = os.Open(path)
            }
        }""")
    source = replace_once(source, "\tif err = verifyChromium(raw); err != nil {",
                          "\tif err = verifyRuntime(raw, a.updateStage); err != nil {")
    source = replace_once(source, "\terr = json.NewDecoder(r).Decode(&m)\n\tr.Close()", """\tmanifest, err := io.ReadAll(io.LimitReader(r, 1<<20))
    r.Close()
    if err == nil {
        err = json.Unmarshal(manifest, &m)
    }
    if err == nil && stage != "" {
        var path string
        path, err = core.OwnedPath(stage, "chromium-runtime-manifest.json")
        if err == nil {
            var staged []byte
            staged, err = os.ReadFile(path)
            if err == nil && !bytes.Equal(manifest, staged) {
                err = fmt.Errorf("prepared runtime manifest mismatch")
            }
        }
    }""")
    source = replace_once(source, unpack, """\tprogress := func(p int) { a.progress.Store(int32(p)) }
    if a.updateStage == "" {
        err = core.Unpack(raw, dir, "aruni-native", "Aruni.exe", progress)
    } else {
        err = core.ApplyPrepared(a.updateStage, dir, "aruni-native", "Aruni.exe", progress)
    }
    if err != nil {
        return err
    }
""")
    writes[adapter / "update_windows.go"] = (ROOT / "installer/update_windows.go").read_bytes()
    entry = core / "cmd/soulu/main_windows.go"
    entry_text = replace_once(entry.read_text(encoding="utf-8"), "import (",
                              'import (\n\t"fmt"\n\t"os"')
    entry_text = replace_once(entry_text, "\ta := soulu.New()", """\ta := soulu.New()
    if handled, err := a.RunUpdate(os.Args[1:]); handled {
        if err != nil {
            fmt.Fprintln(os.Stderr, err)
            os.Exit(1)
        }
        return
    }""")
    writes[entry] = entry_text.encode()
    start = source.index("func (a *Adapter) Remove() error {")
    end = source.index("\n}", start) + len("\n}")
    source = source[:start] + source[end:]
    source = replace_once(source,
        f'func (a *Adapter) AfterRemoval() error {{ return core.CleanupUninstaller(a.dir, "{uninstaller}") }}\n',
        '')
    source = replace_once(source, "\tupdateStage string", "\tupdateStage string\n\tcleanup []string")
    for name in ("uninstall_windows.go", "uninstall_windows.ps1"):
        writes[adapter / name] = (ROOT / "installer" / name).read_bytes()
    writes[file] = source.encode()

    # The generic lifecycle test assumes deletion preserves browser profiles
    # and calls Remove directly from the test executable. Aruni's uninstaller
    # requires explicit user consent from the installed executable.
    writes[adapter / "lifecycle_windows_test.go"] = (
        ROOT / "installer" / "uninstall_windows_test.go").read_bytes()
    file = adapter / "payload_windows_test.go"
    text = file.read_text(encoding="utf-8")
    text = text.replace("Soulu.exe", executable).replace("verifyCEF", "verifyChromium")
    text = text.replace("BundledCEFIntegrity", "BundledChromiumIntegrity")
    writes[file] = text.encode()

    file = core / "core/files_windows.go"
    text = file.read_text(encoding="utf-8").replace("Uninstall Soulu.exe", uninstaller)
    text = replace_once(text, """\tzr, err := zip.NewReader(bytes.NewReader(raw), int64(len(raw)))
\tif err != nil {
\t\treturn err
\t}
\tstage, err := os.MkdirTemp("", "connect-payload-")
\tif err != nil {
\t\treturn err
\t}
\tdefer os.RemoveAll(stage)
\tm := FileManifest{Product: product}""", """\tstage, err := os.MkdirTemp("", "connect-payload-")
\tif err != nil {
\t\treturn err
\t}
\tdefer os.RemoveAll(stage)
\treturn unpackTo(raw, root, stage, product, executable, progress, true)
}

func UnpackPrepared(raw []byte, stage, product, executable string) error {
    return unpackTo(raw, stage, stage, product, executable, nil, false)
}

func unpackTo(raw []byte, root, stage, product, executable string, progress func(int), apply bool) error {
\tzr, err := zip.NewReader(bytes.NewReader(raw), int64(len(raw)))
\tif err != nil {
\t\treturn err
\t}
\tm := FileManifest{Product: product}""")
    unpack_end = '\t\treturn fmt.Errorf("application missing from archive")\n\t}\n'
    text = replace_once(text, unpack_end + "\tfor _, name := range m.Files {\n\t\tp, e := OwnedPath(root, name)",
                        unpack_end + """\tif !apply {
\t\treturn nil
\t}
\treturn applyPrepared(stage, root, m, seen, progress)
}

func ApplyPrepared(stage, root, product, executable string, progress func(int)) error {
    if _, err := ValidateDir(root); err != nil {
        return err
    }
    // The verified runtime manifest supplies the file list. The installer
    // ownership manifest in the staging directory is never used as input.
    manifest, err := OwnedPath(stage, "chromium-runtime-manifest.json")
    if err != nil {
        return err
    }
    raw, err := os.ReadFile(manifest)
    if err != nil {
        return err
    }
    var runtime struct { Files []struct { Path string } }
    if err := json.Unmarshal(raw, &runtime); err != nil {
        return err
    }
    m := FileManifest{Product: product, Files: []string{"chromium-runtime-manifest.json"}}
    seen := map[string]bool{"chromium-runtime-manifest.json": true}
    for _, file := range runtime.Files {
        key := strings.ToLower(filepath.Clean(filepath.FromSlash(file.Path)))
        if seen[key] || key == ManifestName {
            return fmt.Errorf("duplicate or reserved payload path")
        }
        if _, err := OwnedPath(stage, file.Path); err != nil {
            return err
        }
        seen[key] = true
        m.Files = append(m.Files, file.Path)
    }
    if !seen[strings.ToLower(executable)] {
        return fmt.Errorf("application missing from archive")
    }
    return applyPrepared(stage, root, m, seen, progress)
}

func applyPrepared(stage, root string, m FileManifest, seen map[string]bool, progress func(int)) error {
    var err error
    for _, name := range m.Files {
        p, e := OwnedPath(root, name)""")
    text = replace_once(text, "previous.Product == product", "previous.Product == m.Product")
    writes[file] = text.encode()
    file = core / "core/host_windows.go"
    text = replace_once(file.read_text(encoding="utf-8"), '"os"', '"os"\n\t"path/filepath"')
    text = replace_once(text, '\ticon, _ := assets.ReadFile',
                        '\twebviewDataPath := os.Getenv("WEBVIEW2_USER_DATA_FOLDER")\n'
                        '\tif webviewDataPath == "" {\n'
                        '\t\troaming, err := windows.KnownFolderPath(windows.FOLDERID_RoamingAppData, 0)\n'
                        '\t\tif err != nil { return err }\n'
                        '\t\twebviewDataPath = filepath.Join(roaming, "Aruni Setup")\n'
                        '\t}\n\ticon, _ := assets.ReadFile')
    text = replace_once(text, 'WebviewUserDataPath: os.Getenv("WEBVIEW2_USER_DATA_FOLDER")',
                        'WebviewUserDataPath: webviewDataPath')
    writes[file] = text.encode()

    file = web / "setup.js"
    text = file.read_text(encoding="utf-8")
    for old, new in (
        ("Выйдите из CONNECT через меню трея, отключите расширение Chrome и повторите.", "Закройте все окна Aruni и повторите."),
        ("Quit CONNECT from its tray menu, disconnect the Chrome extension and retry.", "Close all Aruni windows and retry."),
        ("Перед удалением выйдите из CONNECT через меню трея.", "Перед удалением закройте все окна Aruni."),
        ("Quit CONNECT from its tray menu before uninstalling.", "Close all Aruni windows before uninstalling."),
        ("Ваши соединения и настройки сохранятся.", "Ваши профили, история и закладки сохранятся."),
        ("Your connections and settings will be kept.", "Your profiles, history and bookmarks will be kept."),
        ("${t.version} ${config.version}", "${t.version} ${config.version} Preview"),
    ):
        text = text.replace(old, new)
    # The shared UI preserves data for other products. Aruni has one removal
    # flow and delegates final cleanup until the setup window exits.
    text += """
text.ru.removeDescription = 'Все данные Aruni, включая профили, историю, закладки, пароли и ключи VPN, будут удалены безвозвратно.';
text.en.removeDescription = 'All Aruni data, including profiles, history, bookmarks, passwords and VPN keys, will be permanently deleted.';
if (uninstall) {
    text.ru.error = 'Не удалось завершить удаление Aruni.';
    text.en.error = 'Aruni removal could not finish.';
}
render();
"""
    text = replace_once(text, ";installed=true;$('progress').value=100;stage='finish';",
        ";if(uninstall){await call('close');return}installed=true;$('progress').value=100;stage='finish';")
    writes[file] = text.encode()

    file = web / "index.html"
    text = replace_once(file.read_text(encoding="utf-8"), "</head>",
                        '<link rel="stylesheet" href="aruni-theme.css"></head>')
    for label, glyph, box, path in (
        ("Свернуть", "−", "0 0 24 24", "M4.5 12h15"),
        ("Закрыть", "×", "0 0 16 16", "m4 4 8 8m0-8-8 8"),
    ):
        text = replace_once(text, f'aria-label="{label}">{glyph}</button>',
                            f'aria-label="{label}"><svg viewBox="{box}" '
                            f'aria-hidden="true"><path d="{path}"/></svg></button>')
    writes[file] = text.encode()

    file = core / "products/soulu.json"
    product = json.loads(file.read_text(encoding="utf-8"))
    product.update(name="Aruni", repository="https://github.com/sanderstripa/sonect",
                   version=version, engine="Chromium Native")
    writes[file] = (json.dumps(product, indent=2) + "\n").encode()
    file = core / "tools/resources/main.go"
    text = replace_once(file.read_text(encoding="utf-8"), '"github.com/tc-hib/winres"',
                        '"github.com/tc-hib/winres"\n\t"github.com/tc-hib/winres/version"')
    text = replace_once(text, 'if len(os.Args) != 4 {\n\t\tpanic("resources ICON MANIFEST OUT")',
                        'if len(os.Args) != 6 {\n\t\tpanic("resources ICON MANIFEST OUT VERSION EXE_NAME")')
    text = replace_once(text, "\trs.SetManifest(manifest)", """\trs.SetManifest(manifest)
	vi := version.Info{}
	vi.SetFileVersion(os.Args[4])
	vi.SetProductVersion(os.Args[4])
	vi.Flags.Prerelease = true
	vi.Set(version.LangNeutral, version.ProductVersion, os.Args[4]+" Preview")
	vi.Set(version.LangNeutral, version.ProductName, "Aruni")
	vi.Set(version.LangNeutral, version.CompanyName, "Aruni")
	vi.Set(version.LangNeutral, version.FileDescription, "Aruni Preview Installer (Windows x64)")
	vi.Set(version.LangNeutral, version.OriginalFilename, os.Args[5])
	rs.SetVersionInfo(vi)""")
    writes[file] = text.encode()
    file = core / "build.ps1"
    text = replace_once(file.read_text(encoding="utf-8"), '"cmd/$Product/resources_windows_amd64.syso")',
                        '"cmd/$Product/resources_windows_amd64.syso",$Version,([IO.Path]::GetFileName($output)))')
    writes[file] = text.encode()
    for source, target in (
        ("ui/aruni-installer-icon.ico", core / "products/soulu.ico"),
        ("ui/branding/aruni-128.png", web / "assets/icon.png"),
        ("installer/aruni-theme.css", web / "aruni-theme.css"),
    ):
        writes[target] = (ROOT / source).read_bytes()
    for target, data in writes.items():
        target.write_bytes(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkout", type=Path)
    args = parser.parse_args()
    try:
        prepare(args.checkout.resolve())
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Installer preparation failed: {error}\n")
