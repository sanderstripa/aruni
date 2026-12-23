# Aruni typography

## One semantic model

| Role | Size (CSS px / DIP) | Line box | Real weight |
| --- | ---: | ---: | ---: |
| display | 32 | 40 | 600 |
| heading1 | 28 | 36 | 600 |
| heading2 | 22 | 28 | 600 |
| heading3 | 18 | 24 | 600 |
| bodyLarge | 16 | 24 | 400 |
| body | 14 | 20 | 400 |
| control | 14 | 20 | 500 |
| compact | 13 | 18 | 400 |
| compactControl | 13 | 18 | 500 |
| caption | 12 | 16 | 400 |

Page titles use heading1, section/dialog titles heading2, cards and subsections
heading3. Descriptions use body; introductory descriptions use bodyLarge.
Buttons use control; tab labels/omnibox/bookmarks and compact menu rows use
compact or compactControl. Timestamps, helper labels and secondary metadata use
caption. Letter spacing is neutral. Compact active/inactive tab labels retain
the same weight to avoid changing text width on activation.

Graphic glyphs have three shared sizes (8/20/32), separate from text hierarchy:
favicon initials, close/arrow/search symbols and empty-state artwork. Existing
SVG/PNG application icons are unchanged.

## Resources and licensing

Official upstream release:
https://github.com/simpals/onest/releases/tag/2.001
Source commit: `8739b1910618a15335e4cc48842052d0ee739ade`.
Unmodified upstream static TTFs Regular (400), Medium (500), SemiBold (600) live
in `ui/fonts/`. The complete upstream SIL Open Font License 1.1 and attribution
are distributed beside them as `OFL.txt`, inside both the ZIP and installer
payload. `ui/fonts/manifest.json` records hashes and provenance.

Browser chrome, tabs, omnibox, suggestions, side tabs, bookmarks, Tab Overview,
downloads, menus, tooltips, site info, permissions, adblock, Reader controls,
Settings and its dialogs, profiles/password/import/update/VPN settings,
Home/New Tab/Startup, History/Clear Data and onboarding are owned HTML surfaces.
They share the same resource loader and semantic model. Unknown favicon initials
and VPN country codes are DOM labels so they use the bundled face rather than a
standalone SVG with an unavailable font.

## Audit and explicit exceptions

`typography-audit-before.json` records every changed CSS selector, its previous
declarations and semantic replacement. Before migration the shell/Home/Settings
used Segoe UI Variable Text / Segoe UI, History/onboarding/Reader controls used
Segoe UI, VPN used Inter/Segoe UI plus an overriding Montserrat font file.
Native installer text used independently constructed Segoe UI fonts. Local
sizes ranged from 7 to 58 px and weights included 300/450/550/650/700/800.
These UI paths are removed; the unused Montserrat binary is removed.

Remaining text-family exceptions:

* `ui/typography.css` and its generator: Segoe UI Emoji and Segoe UI Symbol are
  centralized fallback families for characters absent from Onest, not primary
  UI families. SVG icon resources and glyph sizing remain graphics.
* `ui/site-reader.css`: Georgia/Times New Roman, Arial/Helvetica, system-ui and
  serif/sans-serif remain only in `.reader-article`, preserving the user's
  functional reading-font/size/line-spacing choices. Article title, deck and
  metadata belong to that content mode. Reader toolbar/settings/menu use Onest.
* `scripts/`: historical test fixture CSS describes external article content;
  typography audit tests contain font names as rejected search patterns.

## 2026-12-09 update: system font

Aruni-owned pages, popups and panels no longer bundle Onest or Inter. `--font-ui` is
`system-ui, "Segoe UI", "Segoe UI Emoji", "Segoe UI Symbol", sans-serif` (the font Chromium itself uses on Windows),
the font files and preloads were removed, `typography.js` no longer waits for fonts and the native menu uses Segoe UI.
The installer still uses its own typography metric header; `ui/fonts/manifest.json` is only read for that header.
Reader article content font choices are unchanged.
