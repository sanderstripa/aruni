# Building Aruni (native Chromium)

This procedure builds Chromium's native `chrome` target with the Aruni source
overlay and packages the Windows installer. No embedded browser framework is
used.

## Locked inputs

| Input | Immutable revision |
| --- | --- |
| Chromium 160.0.8195.45 | `c939902b6dafdbe4085a31c5703569f2efd56588` |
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
free SSD, a persistent work directory (for example `C:\aruni-build`), Git,
Python 3, Node.js, PowerShell 7, and network access to GitHub, Chromium Git
storage and CIPD. Keep the work directory between builds: incremental builds
only recompile what changed.

## Direct build

```powershell
python chromium/check_builder.py --work-root C:\aruni-build
./chromium/build-windows.ps1 -WorkRoot C:\aruni-build -Jobs 8
```

The default build is the release configuration in `out/AruniRel`. Use
`-Dev` for the development directory `out/Aruni`.

For 16 GB RAM start with `-Jobs 2`. The first checkout and compilation take
hours. `-PrepareOnly` fetches the locked source and dependencies and applies
the overlay without compiling. The script never cleans an unrelated checkout; if
its revisions differ, use a separate work root.

`build-windows.ps1` builds the installer configuration into `out/AruniRel` with
`args-rel.gn` and compiles `chrome` plus `mini_installer_archive`. Pass `-Dev`
to keep the older development directory `out/Aruni` and `args.gn`. Release
arguments match `args.gn` plus `dcheck_always_on = false`:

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
python chromium/prepare_source.py --chromium-src C:\aruni-build\chromium\src
cd C:\aruni-build\chromium\src
autoninja -C out/AruniRel chrome mini_installer_archive
```

## Installer

`build-installer.ps1` packages `Chrome-bin` from the `mini_installer_archive`
output together with the VPN runtime, the ad blocker library and the speech
runtime, then builds the installer with the pinned shared installer core
(`scripts/build-connect-installer.ps1 -Product aruni`):

```powershell
./chromium/build-installer.ps1 -ChromiumOut <out\AruniRel> `
  -VpnRuntime <vpn-native> -AdblockDll <aruni_adblock.dll> -SpeechDll <aruni_home_speech.dll> `
  -OutputDirectory <empty output directory>
```

An optional `-InstallerCheckout` may point at a clean checkout of the pinned
CONNECT revision. The output is `Aruni-<version>-Preview-Release-x64.exe`, a
the `Aruni-<version>-Update-x64.zip` payload, and identical `SHA256SUMS` and
`SHA256SUMS.txt` manifests. The packaged Aruni product version must match
`chromium/VERSION`, and the packaged Chromium file version must
match `source-lock.json`.

The ad blocker library is built from `adblock/` with Cargo. The offline voice search runtime is built by
`speech/build-speech.ps1`; the speech model is not stored in git and is fetched
during a clean build (`scripts/prepare-home-speech.py`).

## Remote and CI builds

The standard hosted Windows runner only fits the source and transport checks
(about 14 GB of working storage). A full build needs a dedicated self-hosted
Windows runner (label `aruni-chromium` in the workflow) or a larger runner. To
enable the compile job, set the repository variable `ARUNI_CHROMIUM_RUNNER` to
the JSON array of runner labels (optionally `ARUNI_CHROMIUM_WORK_ROOT`). The job
only runs on `main`, with read-only permissions and no persisted credentials.
Never run it for untrusted pull requests.
