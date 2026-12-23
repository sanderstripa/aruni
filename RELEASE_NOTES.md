# Aruni 2.0.0 Developer Preview

## Русский

- Браузер переименован из Sonect в Aruni: имя продукта, интерфейс, профиль `%LOCALAPPDATA%\Aruni` и установщик `Aruni-<версия>-Preview-Release-x64.exe`.
- Удалены оставшиеся файлы и имена Gecko/CEF; сборка идёт только на нативном Chromium.
- Новый установщик на общем ядре CONNECT, по той же схеме, что Screencast. Удаление полностью стирает данные Aruni, включая профиль.
- База: Chromium 160.0.8195.45.
- MCP: изолированное окно «AI-профиль» с оранжевой рамкой, бейджем и кнопкой «Стоп».
- Локальный MCP-сервер `127.0.0.1:17321` выключен по умолчанию; для работы нужен ключ владельца.
- Список разрешённых сайтов с уровнями «Только чтение» и «Чтение и действия»; каждый инструмент можно выключить отдельно.
- Журнал действий с экспортом в CSV и JSON.
- Действия агента: клик, ввод, скачивание и загрузка. Опасные действия, скачивание и загрузка ждут подтверждения «Разрешить» / «Запретить» в окне браузера.
- В настройках появился раздел MCP и карточка MCP на обзоре разделов.

Известные ограничения этой Developer Preview: приёмочные проверки безопасности этапа 4 ещё не выполнены; `aruni-mcp-bridge.exe` пока не входит в установщик. Имя файла установщика сохраняет метку канала Preview: `Aruni-2.0.0-Preview-Release-x64.exe`.

## English

- The browser was renamed from Sonect to Aruni: product name, interface, `%LOCALAPPDATA%\Aruni` profile, and `Aruni-<version>-Preview-Release-x64.exe` installer.
- Remaining Gecko/CEF files and names were removed; the build now uses native Chromium only.
- New installer on the shared CONNECT core, following the same flow as Screencast. Uninstall fully wipes Aruni data, including the profile.
- Base: Chromium 160.0.8195.45.
- MCP: isolated “AI profile” window with an orange frame, badge, and Stop button.
- Local MCP server at `127.0.0.1:17321` is off by default; the owner must issue a key before it can be used.
- Site allowlist with “Read only” and “Read and act” levels; each tool can be turned off separately.
- Action log with CSV and JSON export.
- Agent actions: click, type, download, and upload. Dangerous actions, downloads, and uploads wait for Allow / Deny confirmation in the browser window.
- Settings now include an MCP section and an MCP card on the section overview.

Known limits of this Developer Preview: stage-4 security acceptance tests have not been run yet; `aruni-mcp-bridge.exe` is not bundled in the installer yet. The installer filename keeps the Preview channel label: `Aruni-2.0.0-Preview-Release-x64.exe`.
