<p align="center">
  <img src="ui/aruni-icon.png" width="150" alt="Aruni">
</p>

<h1 align="center">Aruni</h1>

<p align="center">
  A Windows browser on native Chromium with its own interface, built-in VPN,
  and a focus on compactness, privacy, and user control.
</p>

---

**[Download Aruni 2.0.0 Developer Preview for Windows x64](https://github.com/sanderstripa/aruni/releases/download/v2.0.0/Aruni-2.0.0-Preview-Release-x64.exe)** · [Release notes and checksums](https://github.com/sanderstripa/aruni/releases/tag/v2.0.0)

## About

Aruni is an experimental browser for Windows. It is built on **native Chromium**
(currently 160.0.8195.45): the Aruni interface runs as a trusted WebUI surface
inside Chromium's own browser window, and a small native layer connects it to
tabs, profiles, history, bookmarks, settings and Windows integration.

The idea: an interface that does not take up half of the screen, settings where
you expect them, and a VPN that is part of the browser and does not change the
Windows system proxy.

Aruni is in the Developer Preview stage and is actively evolving.

## What it includes

- **Compact interface.** Tabs, address bar and the main actions share one
  top bar. Two layouts: *Main* (the second tab row appears with the second tab)
  and *Compact* (a single row). Light and dark themes and a frosted (matte)
  toolbar are supported.
- **Tab overview, bookmarks sidebar, Home page** with weather and search.
- **Profiles** with separate cookies, cache, sessions and site data, plus an
  incognito mode.
- **Built-in VPN** (Xray and Sudoku configurations) that works inside Aruni
  and does not touch the Windows system proxy.
- **Address bar** that combines URL input and search, with suggestions from
  history, bookmarks and open tabs.
- **Own ad blocker** (Rust engine, bundled filter lists).
- **Import** from Chrome, Edge and Chromium profiles (bookmarks, history and
  more; see [BROWSER_IMPORT.md](BROWSER_IMPORT.md)).
- **Offline voice search on Home.**

This is a Developer Preview. The VPN, the ad blocker and voice search have had only
limited testing in the native Chromium build; see the known limitations in
[chromium/README.md](chromium/README.md).

## Download

Installers are published in the **Releases** section of this repository, with a
SHA-256 checksum next to each installer.

## Build from source

The browser is built from a pinned Chromium revision plus the overlay in
[`chromium/`](chromium/). See [chromium/README.md](chromium/README.md) for how
the overlay works and [chromium/BUILDING.md](chromium/BUILDING.md) for the
build and installer procedure.

## Repository layout

| Path | Contents |
| --- | --- |
| `chromium/` | Native Chromium overlay: source patcher, native handlers, WebUI bridge, build and installer scripts, tests |
| `ui/` | Aruni interface (HTML, CSS, JS), fonts, branding, third-party scripts |
| `vpn/` | VPN helper and native host |
| `adblock/` | Ad-blocking engine (Rust) and filter lists used by the Chromium build |
| `installer-core.json` | Pin of the shared CONNECT installer core used to build the Windows installer |
| `scripts/` | Branding, typography, VPN component and runtime preparation scripts |

---

Aruni is under active development. Some Developer Preview features may change as the
project evolves.
