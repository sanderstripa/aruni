# Aruni identity and installer

## Production assets

`ui/branding/aruni-master.svg` is the newly drawn, editable vector source. Three blue petal regions with a dark central overlap use smooth fills without a background, stroke, external
image, shadow or filter. Generated raster studies were rejected for edge artifacts;
no generated study or previous icon is part of the master.

Render this SVG at 4096px or above with an SVG renderer, then run
`python scripts/export-branding.py rendered-master.png` (Pillow required).
The exporter crops transparent master margins, fits the silhouette without changing
proportions, and leaves max(1px, round(size * 0.02)) safety margin on each side.
Positive-kernel, premultiplied-alpha resizing avoids color ringing.

PNG exports: 16, 20, 24, 32, 40, 48, 64, 128, 256, 512 and 1024. All six shipped
ICO aliases contain the same nine PNG-backed 32-bit frames through 256px.
`manifest.json` records their common SHA-256. All three legacy PNG aliases now
contain the same new 1024px export. The obsolete opaque JPEG is removed.
`browser-icon.svg` resolves the replaced `browser-icon.png`.

The main exe RC file embeds the canonical ICO. Both NSIS Icon and UninstallIcon,
the setup wrapper and two shortcuts use that same identity. The installer uses
`aruni-512.png` for its visible logo. The browser already requests the correct
large/small Windows icon sizes; the installer now does too.

Shortcuts use `aruni-icon-v20261018.ico` to avoid the v24 shell-cache entry. Installation
replaces all shipped aliases and the old v24 and v44 ICOs' content, removes the JPEG, recreates
desktop/Start shortcuts and sends shell change notifications. Windows can retain
a separately pinned old shortcut or an icon in a running Explorer process;
unpin/re-pin or Explorer refresh may be needed on an upgraded machine. The
installer does not delete users' unrelated pinned shortcuts.

## Shared installer

The Windows installer is built from the pinned CONNECT installer core
(`installer-core.json`) with `-Product aruni`. The four-stage window is
language, install options, progress and done. Uninstall uses the guided removal
screen and wipes Aruni data. The installer icon is `ui/aruni-installer-icon.ico`,
which matches `products/aruni.ico` in the pinned core.

## Validation

`scripts/verify-branding.py` checks every asset alias, nine frames, alpha, large
silhouette bounds and absence of opaque legacy files. On Windows, `--binary`
loads every executable icon group and compares every frame's pixels against the
new production export, supporting PNG and DIB resources.
`--shortcut` checks the small/large icons actually returned by Windows Explorer
for both installed shortcuts (excluding its standard shortcut-arrow overlay).
`--window` checks the running browser's actual small and large HICON pixels.

The main build requires these checks for Aruni.exe, setup, payload and installed
uninstaller. Existing native suites remain mandatory. The installer mouse smoke
test checks drag, three screens, persistent finish, launch enabled/disabled,
direct close, shortcut/Installed Apps targets and actual uninstall. Screenshots
are uploaded as `Aruni-visual-checks`; final artifacts include the verified engine
version and source SHA. Publication requires all mandatory checks and
HEAD == origin/main == build SHA.

Inspect actual screenshots against the concept and verify taskbar/Start/desktop
on the target user's display scaling before calling visual sign-off complete.
External sites, a real authenticated account, live VPN endpoints and existing
pinned shortcut caches still require checks on the user's machine; automated
coverage cannot establish those external states.
