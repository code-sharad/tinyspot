# XDG Icons, Multi-Browser Bookmarks, Theme Picker, and Settings

- **Date:** 2026-12-28
- **Status:** Implemented (`1c4e49b`, `9d3c430`, `680b662`, and `a179c4a` committed; tests and hidden-idle PSS re-measured in [Bug-fix pass and tray icon](bug-fix-pass-and-tray.md); full live Hyprland focus/visibility verification remains)
- **Related docs:** [Roadmap](../ROADMAP.md) · [Features](../FEATURES.md) · [Architecture](../ARCHITECTURE.md) · [Performance](../PERFORMANCE.md)

## Committed changes

### `1c4e49b` — Real XDG application icons
- `src/desktop_apps.{h,cpp}`: Added `DesktopApps::resolveIconUrls()` to resolve XDG icon theme lookups to `file://` URLs.
- `src/models.h`: Added `iconUrl` to `Entry` and `DesktopApp`.
- `src/backend.{h,cpp}`, `src/Main.qml`: Exposed `selectedEntryIconUrl` and rendered real app icons with glyph fallback in result rows.
- `tests/m1_tests.cpp`: Added `iconUrlResolution()`.

### `9d3c430` — Multi-browser bookmarks, theme picker, and settings page
- `src/bookmarks.{h,cpp}`: Added Chromium JSON and Gecko `places.sqlite` bookmark parsing with safe `http`/`https` URL validation, browser source discovery, and safe URL launching (`xdg-open` or verified browser binary).
- `src/settings_store.{h,cpp}`: Added atomic `0600` JSON settings persistence at `$XDG_CONFIG_HOME/omarchy-launcher/settings.json`.
- `src/theme.{h,cpp}`: Added built-in presets (`system`, `dark`, `light`), installed Omarchy theme discovery (`omarchy:<slug>`), corner radius override (`-1` for Hyprland auto or `0..16`), and allowlisted `omarchy-theme-set` desktop application (`applyThemeToSystem`).
- `src/SettingsView.qml`, `src/resources.qrc`, `src/Main.qml`: Added four-tab Settings view (**Bookmarks**, **Appearance**, **General**, **Shortcuts**) toggled via `Ctrl+,` and the `settings` IPC command (`src/main.cpp`), plus `Escape` return to search.
- `src/main.cpp`: Increased panel height from `492` to `520` (`680×520`) and added `settings` IPC command.
- `CMakeLists.txt`, `tests/bookmarks_settings_tests.cpp`: Added bookmark, settings, theme, and offscreen QML Settings tests.

### `680b662` — OS-installed browser scanning & Brave Origin
- `src/bookmarks.cpp`, `src/models.h`, `src/settings_store.{h,cpp}`, `src/backend.cpp`, `src/SettingsView.qml`: Added `installed` detection for OS-installed browsers (even before a bookmarks file exists) and added `brave-origin` support.

## `a179c4a` — Async auto-discovered bookmarks, opt-out schema, dedup, frecency, and lazy settings

1. **Dynamic `libsqlite3` loading (`CMakeLists.txt`, `src/bookmarks.cpp`)**
   - Removed compile-time `SQLite3::SQLite3` link from `omarchy_launcher_lib` / `omarchy-launcher` (retained only for `omarchy_launcher_bookmarks_settings_tests` to synthesize test DBs).
   - Resolved the minimal SQLite3 C ABI dynamically via `QLibrary` only when scanning Gecko `places.sqlite` read-only snapshots, keeping `libsqlite3` out of memory when unused.

2. **Broader browser auto-discovery & custom paths (`src/bookmarks.{h,cpp}`, `src/models.h`, `src/settings_store.{h,cpp}`, `src/SettingsView.qml`)**
   - Auto-scans `$XDG_CONFIG_HOME` (depth 1 and vendor/product depth 2, ignoring unrelated dirs), classic Gecko dotdirs (`~/.mozilla/firefox`, `~/.zen`, `~/.librewolf`, `~/.floorp`, `~/.waterfox`), Flatpak (`~/.var/app`), and Snap (`~/snap`).
   - Covers 15 known browsers: `brave-origin`, `brave`, `chrome`, `chromium`, `vivaldi`, `edge`, `opera`, `thorium`, `helium`, `firefox`, `zen`, `librewolf`, `floorp`, `waterfox`, `mullvad`.
   - Adds user-supplied `customBookmarkPaths` (max 20, sanitized absolute/`~/` paths) with Add/Remove UI and inline error feedback.
   - Cross-references `DesktopApps` to populate browser icons and verified launch binaries.

3. **v2 opt-out settings schema (`src/settings_store.{h,cpp}`)**
   - Replaced allowlist `enabledBrowsers` with opt-out `disabledBrowsers` so newly discovered browsers default to enabled.
   - Automatically migrates legacy v1 `enabledBrowsers` arrays against `legacyKnownBrowserIds()`.

4. **Deduplication, frecency, caching, live watch & async scanning (`src/bookmarks.{h,cpp}`, `src/backend.{h,cpp}`)**
   - Cross-browser URL deduplication (`normalizeCanonicalUrl`, `stableBookmarkId`) merging `browserIds`/`browserNames` and sorting by frecency/recency (`visitCount`, `lastActiveUs`).
   - Per-browser raw entry cache (`m_rawBookmarksByBrowser`) for instant enable/disable toggling without disk rescans.
   - File cache keyed by `(mtimeMs, size, walMtimeMs, walSize)` plus `QFileSystemWatcher` debounced live reload.
   - Asynchronous scanning on `QThreadPool::globalInstance()` with generation cancellation (`m_bookmarkScanGen`) and `bookmarksScanning` UI state.
   - Bounds: `kMaxBookmarksPerFile = 5000`, `kMaxJsonDepth = 32`, `kMaxJsonBytes = 32 MiB`, `kMaxSqliteBytes = 128 MiB`, `kMaxGlobalBookmarks = 25`.

5. **True lazy-loaded Settings view (`src/Main.qml`, `src/SettingsView.qml`)**
   - Switched `Loader` from inline `sourceComponent` to `source: "qrc:/SettingsView.qml"` so `SettingsView.qml` is neither parsed nor instantiated until opened.
   - Moved radius derivation and `backend.closeSettings()` directly into `SettingsView.qml`.

6. **Expanded tests (`tests/bookmarks_settings_tests.cpp`)**
   - Covers v1→v2 opt-out migration, custom paths, cross-browser deduplication & frecency sorting, instant per-browser toggle, async background scanning, theme discovery, and lazy `SettingsView` instantiation check (`findChild("settingsView") == nullptr` before `Ctrl+,`).

## Verification notes

- `/usr/lib/qt6/bin/qmllint --unqualified disable src/Main.qml src/SettingsView.qml` — exit `0`, zero warnings.
- Release binary grew from **938 KiB** at `a179c4a` to **1,685,456 bytes (~1,646 KiB)** after the search features, tray icon, and bug-fix pass on 2026-12-28.
- **Verified:** Full `./bin/test` (5/5 suites) and `qmllint` pass after the follow-up phases; see [Bug-fix pass and tray icon](bug-fix-pass-and-tray.md) and [Performance](../PERFORMANCE.md).
- **Pending:** Full live Hyprland focus/visibility checklist and desktop-baseline task comparison remain for M1 exit.
