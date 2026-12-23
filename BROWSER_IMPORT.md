# Browser import

## Import 3.0 (Chromium port)

Import now uses one two-pane dialog in Settings → Profiles and data → Import data.

**Where to start**
- Settings card:
  - «Из другого браузера» opens the dialog;
  - «Из файла» opens the dialog on the file sources;
  - the card shows the last import (date, source, number added).
- The bookmarks panel menu «Импортировать закладки…» opens the same dialog on «Закладки из HTML»:
  `aruniOpenSettingsSurface('profiles','importHtml')`.
  The old JavaScript bookmark importer in `navigation.js` is gone.
- First run: the import step is inline, with no separate step 3.
  - Detected browsers are listed and the first one is marked as a suggestion, but nothing is selected until the user clicks.
  - After a click, the data chips show real counts.
  - Import runs in place, with per-category progress and a result.
  - A link opens the full dialog for files and other profile folders.

**Dialog**
- Left pane, sources:
  - detected browser profiles, grouped by browser;
  - «Другая папка профиля…»: the existing portable-profile picker, Firefox included;
  - files: bookmarks HTML, passwords CSV, open-tabs HTML.
- Right pane: one switch per category, with the real count, or the reason it is unavailable:
  - nothing to import;
  - the browser is open and the file is locked;
  - a protected session;
  - not supported.
- When `running` is reported, a «Проверить снова» banner asks the user to close the source browser.
- Passwords from Chromium-family browsers stay CSV-only. «Выбрать CSV…» attaches a CSV to the same run, sent as `passwordsFile`.
- Footer: destination profile (or a new profile), Cancel, Import.
- Progress view: polls `browser.import.progress` every 400 ms and shows waiting / running / done per category. Cancel keeps the data already written.
- Result view: totals (Добавлено / Уже было / Ошибки), a line per category, and «Повторить» for a failed category.
- The last result is saved in `localStorage['aruni.lastImport']`.
- The dialog is built with DOM APIs only (no innerHTML; Trusted Types stay enforced).

**Native API** (`aruni_message_handler.cc`)

`browser.import.capabilities` returns, for Chromium-family profiles:
`{bookmarks|history|autofill|tabs: {status: available|not_found|blocked, count?, reason?}, passwords: {status: csv}, preferences: {status: unsupported}, running}`.
- History and autofill are counted from a private copy of the database.
- `running` is true when `lockfile` exists in the profile or its User Data folder.
- Other sources report `available` / `unsupported` per category.

`browser.import.run` returns `{status: ok|partial|error|cancelled, categories: {key: {status, imported, skipped, failed, message}}}`.
- One run can combine:
  - a browser profile with an attached password CSV;
  - Firefox with its session tabs;
  - any file source.
- Writes from Chromium's out-of-process importer (Firefox, HTML bookmarks) go through `AruniProfileWriter`, so they are counted and deduplicated the same way as Aruni's own Chromium readers.

`browser.import.progress` returns `{completedCategories, running, categories}`, where `categories` holds the per-category report written so far.

**Duplicates**
- Bookmarks are merged into the existing bookmarks bar. There is no «Imported from» folder.
  - A URL with the same title in the same folder is skipped.
  - Folders with the same name are reused.
- History: a URL is skipped when Aruni already has an equal or later last visit.
- Passwords (CSV): existing entries win; conflicts are counted as skipped.
- Autofill: values are updated in place, and repeats are not counted as skipped.
- Tabs: URLs already open in the destination window are skipped. The limit is 500 tabs per file.

**Not imported:** cookies, extensions, payment data, and protected Chromium passwords (use a CSV export).

**Test hook.** With the environment variable `ARUNI_IMPORT_TEST_ROOT` set:
- discovery scans only that folder (for both Local and Roaming locations) and skips the ImporterList (Firefox) entries;
- `browser.import.file` accepts `{kind, path}` for a file inside the folder, with no file dialog.

`scripts/test-browser-import-native.py <chrome.exe>`:
- builds a synthetic Chrome profile (5 bookmarks, 12 history rows, 4 autofill values) plus HTML and CSV files;
- starts an isolated Aruni off-screen;
- checks counts, progress, results, repeat runs (everything skipped), HTML bookmarks, tabs, and lockfile detection.
