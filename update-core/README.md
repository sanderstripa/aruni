# Aruni Update Core

Aruni uses the shared Go updater from Screenshot's `rust-edition/update-core`,
revision `4269428b5b0f78951767895db00f5f7323bccbe4`. Its Windows build is bound
to the Aruni product name, repository and installed version.

Publish each stable `v<version>` tag with
`Aruni-<version>-Preview-Release-x64.exe`, `Aruni-<version>-Update-x64.zip`
and `SHA256SUMS.txt`. Aruni 2.0.7 uses the EXE to migrate to the new updater.
Aruni 2.0.8 and later use Update Core to install the ZIP. Release discovery
tries GitHub REST first and falls back to the official stable-release redirect
and its tag-specific checksum manifest.

Update Core checks the archive digest, executable version and runtime file
manifest before replacing installed files. It extends the existing installation's
ownership record, journals replacements and waits for the restarted browser
to acknowledge readiness. A failed startup restores prior files and attempts to
relaunch the previous version with the same profile. A later update check offers
to recover an interrupted transaction. The existing CONNECT uninstaller remains
in place.

On Windows, run `go test ./...` from this directory. To exercise the transaction
on a local 2.0.8 release archive, set `ARUNI_TEST_UPDATE_ZIP` to the ZIP's
absolute path. To verify that an extracted build signals browser readiness with
an isolated profile, run `python lifecycle.py <path-to-Aruni.exe> --aruni`.
