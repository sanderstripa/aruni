# Aruni on native Chromium

Aruni runs on **native Chromium 160.0.8195.45** (not an embedded framework).
This directory is the source overlay that turns a pinned Chromium checkout into
Aruni: the Aruni interface is registered as a trusted WebUI surface in
Chromium's own (Webium) browser window, and native handlers connect it to the
browser.

**Status:** Aruni 2.0.0 Developer Preview is built from this overlay. It is a
Developer Preview; see "Known limitations" below.

## How it works

* `prepare_source.py` applies the overlay to a Chromium source tree. It copies
  the interface from `ui/` and `chromium/ui/`, adds the native handlers from
  `native/`, and patches a small, listed set of upstream files. Every upstream
  anchor must match exactly once, and each upstream file is checked against the
  hash recorded in `upstream-files.json` before it is patched, so a changed
  upstream file fails loudly instead of being patched silently. `python chromium/prepare_source.py --chromium-src
  <src> --check` verifies the overlay without compiling.
* `ui/` is the Aruni interface (shell, Home, settings, onboarding, history).
  `chromium/ui/` contains the Chromium-specific host scripts and styles.
  `native-bridge.js` provides the `window.aruniQuery` request function that the
  interface scripts use to talk to the native side over Chromium's WebUI message
  channel.
* `native/` holds the native handlers: tab and window model, settings, Home,
  history, permission prompts, menus, ad blocker host, VPN controls and
  offline voice search host.
* `pack_installer_payload.py` and `build-installer.ps1` package the Chromium
  runtime, VPN runtime, ad blocker and speech runtime and build the Windows
  installer with the pinned shared installer core (`installer-core.json`,
  `scripts/build-connect-installer.ps1 -Product aruni`).
* `args.gn`, `source-lock.json`, `VERSION` define the build configuration, the
  pinned Chromium and depot_tools revisions, and the product version.

## Tests

```powershell
python -m unittest discover -s chromium/tests -p "test_*.py" -v
python chromium/tests/run_mcp_policy_test.py
go test -C chromium/mcp/bridge ./...
node --test chromium/tests/native-bridge.test.cjs
python chromium/tests/check_upstream.py
python chromium/prepare_source.py --chromium-src <chromium\src> --check
python chromium/check_builder.py --work-root C:\aruni-build --report-only
```

The CI workflow (`.github/workflows/chromium-preview.yml`) runs the source
checks on a standard runner. A full compilation needs a large Windows builder
(see [BUILDING.md](BUILDING.md)) and is only run when one is configured.

## Known limitations

* First-open hitches on a fresh profile: the first new tab and the first tab
  overview open or close of a profile's first session can take 50-120 ms because
  the GPU process compiles pipelines once. Later opens, and opens after a
  restart, are mostly at the normal 60 fps.
* Dragging the window by mouse has not been verified on this build.
* Offline voice search is not fully tested; real VPN tunnels and the ad blocker
  have had only limited testing in this build.
* Native overlay changes depend on the pinned Chromium revision; moving to
  another Chromium version requires re-checking every upstream anchor.
