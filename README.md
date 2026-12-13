<p align="center">
  <img src="ui/sonect-icon.png" width="150" alt="Sonect">
</p>

<h1 align="center">Sonect</h1>

<p align="center">
  A Windows browser on native Chromium with its own interface, built-in VPN,
  and a focus on compactness, privacy, and user control.
</p>

---

**[Download Sonect 1.1.0 Preview for Windows x64](https://github.com/sanderstripa/sonect/releases/download/v1.1.0/Sonect-1.1.0-Preview-Release-x64.exe)** · [Release notes and checksums](https://github.com/sanderstripa/sonect/releases/tag/v1.1.0)

## About

Sonect is an experimental browser for Windows. It is built on **native Chromium**
(currently 160.0.8195.20): the Sonect interface runs as a trusted WebUI surface
inside Chromium's own browser window, and a small native layer connects it to
tabs, profiles, history, bookmarks, settings and Windows integration.

The idea: an interface that does not take up half of the screen, settings where
you expect them, and a VPN that is part of the browser and does not change the
Windows system proxy.

Sonect is in the Preview stage and is actively evolving.

## What it includes

- **Compact interface.** Tabs, address bar and the main actions share one
  top bar. Two layouts: *Main* (the second tab row appears with the second tab)
  and *Compact* (a single row). Light and dark themes and a frosted (matte)
  toolbar are supported.
- **Tab overview, bookmarks sidebar, Home page** with weather and search.
- **Profiles** with separate cookies, cache, sessions and site data, plus an
  incognito mode.
- **Built-in VPN** (Xray and Sudoku configurations) that works inside Sonect
  and does not touch the Windows system proxy.
- **Address bar** that combines URL input and search, with suggestions from
  history, bookmarks and open tabs.
- **Own ad blocker** (Rust engine, bundled filter lists).
- **Import** from Chrome, Edge and Chromium profiles (bookmarks, history and
  more; see [BROWSER_IMPORT.md](BROWSER_IMPORT.md)).
- **Offline voice search on Home.**

This is a Preview. The VPN, the ad blocker and voice search have had only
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
| `ui/` | Sonect interface (HTML, CSS, JS), fonts, branding, third-party scripts |
| `vpn/` | VPN helper and native host |
| `cef/soulu/adblock/` | Ad-blocking engine (Rust) and filter lists. The folder name is historical; it is used by the Chromium build |
| `installer/` | Installer assets and typography metrics |
| `scripts/` | Branding, typography, VPN component and runtime preparation scripts |

---

Sonect is under active development. Some Preview features may change as the
project evolves.
