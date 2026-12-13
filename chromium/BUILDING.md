# Building Sonect (native Chromium)

This procedure builds Chromium's native `chrome` target with the Sonect source
overlay and packages the Windows installer. No embedded browser framework is
used.

## Locked inputs

| Input | Immutable revision |
| --- | --- |
| Chromium 160.0.8195.20 | `898886e262c2e43ef3558ca73b7d988b67b82b51` |
| depot_tools | `816da11f80777dcf8c10bdaa84df18450dcba12a` |

Chromium DEPS pins the dependency and tool downloads. depot_tools self-update
is disabled. Exact binary reproducibility has not been established:
Windows/Visual Studio servicing versions and generated build metadata can affect
the final bytes.

## Builder requirements

The pinned revision's `docs/windows_build_instructions.md` requires Visual
Studio 2026 18.x with C++ desktop tools and MFC/ATL, Windows SDK 10.0.28000.x,
SDK Debugging Tools, Windows 10+ x64 and at least 100 GB of free NTFS space.
This project's preflight (`check_builder.py`) additionally requires 16 GB RAM.

Practical recommendation: Windows 11 x64, 16 cores, 64 GB RAM, at least 300 GB
free SSD, a persistent work directory (for example `C:\sonect-build`), Git,
Python 3, Node.js, PowerShell 7, and network access to GitHub, Chromium Git
storage and CIPD. Keep the work directory between builds: incremental builds
only recompile what changed.

## Direct build

```powershell
python chromium/check_builder.py --work-root C:\sonect-build
./chromium/build-windows.ps1 -WorkRoot C:\sonect-build -Jobs 8
```

For 16 GB RAM start with `-Jobs 2`. The first checkout and compilation take
hours. `-PrepareOnly` fetches the locked source and dependencies and applies
the overlay without compiling. The script never cleans an unrelated checkout; if
its revisions differ, use a separate work root.

`build-windows.ps1` builds into `out/Soulu` with `args.gn`. The release builds
of Sonect use a separate `out/SonectRel` directory with the same arguments plus
`dcheck_always_on = false`:

```
target_os = "win"
target_cpu = "x64"
is_debug = false
is_component_build = false
is_official_build = false
is_chrome_branded = false
dcheck_always_on = false
symbol_level = 1
blink_symbol_level = 0
v8_symbol_level = 0
chrome_pgo_phase = 0
use_remoteexec = false
```

After editing the overlay, re-apply it and rebuild incrementally:

```powershell
python chromium/prepare_source.py --chromium-src C:\sonect-build\chromium\src
cd C:\sonect-build\chromium\src
autoninja -C out/SonectRel chrome mini_installer_archive
```

## Installer

`build-installer.ps1` packages `Chrome-bin` from the `mini_installer_archive`
output together with the VPN runtime, the ad blocker library and the speech
runtime, then builds the installer with the pinned installer core:

```powershell
./chromium/build-installer.ps1 -ChromiumOut <out\SonectRel> -InstallerCheckout <installer checkout> `
  -VpnRuntime <vpn-native> -AdblockDll <soulu_adblock.dll> -SpeechDll <sonect_home_speech.dll> `
  -OutputDirectory <empty output directory>
```

The output is `Sonect-<version>-Preview-Release-x64.exe` and a runtime payload
ZIP. The installer's file version must match `source-lock.json`.

The ad blocker library is built from `cef/soulu/adblock/` with Cargo (the folder
name is historical). The offline voice search runtime is built by
`speech/build-speech.ps1`; the speech model is not stored in git and is fetched
during a clean build (`scripts/prepare-home-speech.py`).

## Remote and CI builds

The standard hosted Windows runner only fits the source and transport checks
(about 14 GB of working storage). A full build needs a dedicated self-hosted
Windows runner (label `soulu-chromium` in the workflow) or a larger runner. To
enable the compile job, set the repository variable `SOULU_CHROMIUM_RUNNER` to
the JSON array of runner labels (optionally `SOULU_CHROMIUM_WORK_ROOT`). The job
only runs on `main`, with read-only permissions and no persisted credentials.
Never run it for untrusted pull requests.
