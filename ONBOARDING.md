# Aruni first-run setup

The six-step local flow runs in one native content tab beneath the existing browser shell. It uses existing profile settings, SitePolicy, PasswordVault/importer and VPN helper services. No Settings 2.0, alternative configuration store, cloud importer or new engine is introduced.

## Profile eligibility and persistence

State resides in `Profiles/<id>/aruni-settings.json`, under `onboarding`: status (`not_started`, `completed`, `skipped`), step, draft source/category/privacy choices and native outcomes. The existing atomic WriteJson writer is used. Completed/skipped flows never launch automatically again. A pending flow resumes its stored step. Incognito never receives a marker or privileged onboarding bridge. The bridge accepts only the exact packaged document in the active normal tab of the active profile; it cannot invoke arbitrary shell/settings APIs.

Import intent is saved before work starts. Its native report is saved to the originating profile even if the user switches profiles during the background operation. A saved report suppresses repeat import. An interrupted operation requires review in the ordinary password manager and does not run automatically again. Source deduplication and DPAPI encryption remain unchanged. Keys are not persisted in onboarding drafts.

## Import capabilities

The visible sources are `DiscoverPasswordSources` intersected with the installed executable catalog from `DiscoverImportBrowsers`. Chrome and Edge executable paths come from Windows App Paths or supported installation directories; Firefox uses the same installation discovery and its registered profiles.ini. Only readable existing supported password stores appear. Multiple browser profiles are separate single-source radio choices. There is no misleading import-all control.

All current providers support passwords only. Bookmarks and history are explicitly disabled. Chrome/Edge DPAPI and supported v10/v11 AES-GCM records use the existing local importer; v20 App-Bound records remain protected. Firefox uses installed NSS and never bypasses a primary password. The UI displays actual imported/skipped/protected/failed counts and retains partial/error results before continuing. No detected source produces a usable clean-start/skip state without fake rows.

Icons are extracted from each detected executable with ExtractIconEx/DrawIconEx and supplied as local bitmap data. No downloaded browser logos or machine-specific static icon paths are bundled. If executable icon extraction fails, the name remains usable without a fabricated brand icon.

## Privacy

Advertising updates SitePolicy's existing global `blocking.enabled`. Sensitive permissions update existing defaults for camera, microphone, geolocation and notifications: on means Ask; off means Block, never blanket Allow. Existing per-site exceptions are preserved. Ordinary site/settings controls see exactly these rules after restart. Skip leaves rules unchanged.

## VPN and Windows defaults

The ordinary Settings parser is extracted to `ui/vpn-key.js` and shared by onboarding. It retains the existing Settings parser for VLESS/Xray and Sudoku formats. The shipped native helper was verified to reject Sudoku with 'Ссылка должна начинаться с vless://.'; onboarding therefore advertises and accepts Xray/VLESS only. Format checking is clearly distinguished from backend validation. The existing native helper validates and saves with `save_profile`; no connect action is sent. Its real profile ID and the existing global VPN settings are reused. VPN remains global in the current architecture; onboarding status remains profile-specific. No Windows proxy mutation is added.

## Visuals and accessibility

Production `ui/branding/aruni-128.png` and `aruni-512.png` are composited unchanged. No concept logo is imported. `ui/onboarding-landscape.png` is one shared locally packaged generated landscape. Neutral SVG bookmark/clock/key elements, a glass shield and tunnel provide step illustrations without third-party brands. Real browser icons occur only in the source list. The existing Windows shell and window controls remain in place.

The shared background was made with the built-in imagegen tool using this prompt: "Production UI hero background only, wide 2.6:1, airy soft blue and white glass-like landscape, smooth icy blue hills, pale luminous sky, reflective blue lake and delicate white flowing light trails, quiet composition with blank space for separately composited production assets. No text, logos, icons, petals, UI, browser logos or stock imagery."

Native radio/checkbox semantics, labelled password input, switch roles, visible focus, Enter activation, Tab/Shift+Tab and non-dismissive Escape are supported. Selections persist on Back. Every viewport uses a bounded card with internal content scrolling; hero proportions reduce on small heights. Dark system theme cannot recolor the fixed reference palette.

