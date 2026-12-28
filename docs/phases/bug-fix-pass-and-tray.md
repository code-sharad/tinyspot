# Bug-fix pass (Steps 1–4), remaining hardening, and tray icon

- **Date:** 2026-12-28
- **Status:** Done (committed, verified)
- **Related docs:** [Architecture](../ARCHITECTURE.md) · [Performance](../PERFORMANCE.md) · [T3 UI checklist](../T3-UI-CHECKLIST.md) · [Hyprland checklist](../HYPRLAND-CHECKLIST.md)

## Commits

### `98a1d48` — Step 1: launch cwd, Settings toggles, `settings` IPC focus
- Desktop apps, terminals, folder/URL openers, Omarchy commands, clipboard helpers, and theme apply now launch with `QDir::homePath()` when `Path=` is empty/invalid/relative; valid absolute `Path=` is honored.
- Removed duplicate `TapHandler` from `ToggleSwitch` so `SettingRow` and browser rows toggle once.
- `settings` IPC skips queued `focusSearch()`; `focusSearch()` is a no-op while Settings is open and `focusSettings()` focuses the lazy-loaded view.
- Regression tests: `launchAppUsesHomeCwdWhenPathEmptyOrRelativeAndHonorsValidPath`, `qmlSettingsToggleSwitchesToggleOnceOnClick`, `qmlSettingsFocusNotStolenByQueuedFocusSearch`.

### `50815e9` — Step 4: radius, prefix validation, theme watchers, polish
- `cardRadius`/diagnostics derive from effective `theme.radius`; Auto follows Hyprland `decoration:rounding`.
- Bookmark prefix input resyncs to normalized backend value; colliding source prefixes are rejected with an error and resolved on load.
- Theme TOML parser strips trailing comments; installed Omarchy theme changes/additions are watched live.
- Fixed overlay status/error note, precise custom path/root validation messages, sample-mode display filtering/max rows, adaptive-ranking usage notification, and result scroll-thumb offset.
- Added `tests/polish_tests.cpp` (6 suites).

### `8577b0d` — Step 3: calculator, Google retry, IPC, URLs, clipboard, worktrees
- Calculator strict 3-digit grouping; bare `e` intentionally remains non-calc (use `= e` or `2 * e`) to avoid hijacking single-letter searches; function-call commas are argument separators (follow-up `3af62a9` hardened grouping inside calls).
- `GoogleSearchClient::suggestionsFailed` clears the query key so failed/invalid lookups retry; valid empty responses do not loop.
- IPC buffers until newline/EOF and CLI exits non-zero on `error ...` replies.
- Bookmark display URLs keep non-default port and query string.
- Clipboard previews avoid appending an ellipsis to exact-max-length text.
- Worktree registration requires existing directories, rolls back on save error, skips persistence in Sample mode, and surfaces settings save errors in the status banner.
- Regression tests added in `tests/features_tests.cpp`.

### `fb4722d` — Step 2: status, footer hints, reset/roots, Stay Awake, lock clearing
- `resetForOpen()` clears stale `lastStatus` so footer mode hints return.
- `FooterModeHint` priority-fits quick-mode hints into the available width; no clipping at 680px.
- `resetSettings()` clears/rescans file index and emits `filesChanged()`.
- `fileSearchRootsConfigured` persists explicit empty root lists so removing the last root stays empty.
- Stay Awake status refreshes on live refresh, command availability changes, and toggle-idle completion.
- Hyprland lock state (`j/locked`) is polled while the panel is visible; locking clears clipboard/Google caches and query and dismisses the panel.
- Regression tests: `step2StateResetRootsLockAndStayAwake`, `footerModeHintsNeverOverflowWithAllModesEnabled`.

### `df053cf` — system tray icon
- Lightweight `org.kde.StatusNotifierItem` + `com.canonical.dbusmenu` tray icon using `Qt6::DBus` (no Qt Widgets): open/hide launcher, Settings, Refresh Index, Restart, Quit; re-registers if the watcher restarts; `--no-tray` opt-out.
- Restart uses `systemctl --user restart omarchy-launcher.service` when running under the transient systemd unit, otherwise respawns standalone with preserved flags and exits cleanly.
- Unit test `trayIconMenuPixmapAndSignals`.

### `3af62a9` — remaining hardening
- Background file-index workers capture a shared cancellation token (`std::shared_ptr<std::atomic<quint64>>`) so cancellation is safe if `Backend` is destroyed mid-scan.
- `OmarchyControls` destructor and new `Theme` destructor stop/delete child `QProcess`es (`m_proc`, `m_stayAwakeProc`, toggle-idle, `hyprctl`) to eliminate `QProcess: Destroyed while process is still running` warnings.
- Calculator disables comma thousands grouping inside function-call arguments (`max(1,234)` = 234; `max(2,8,5)` = 8; top-level `1,000 + 250` = 1250).
- IPC reply write helper consolidates write/flush/disconnect (normal newline clients receive replies; EOF dispatch is dispatch-only because `QLocalSocket` tears down half-closed sockets).

## Verification
- `./bin/test`: **5/5 suites passed** (Release, zero compiler warnings); `qmllint --unqualified disable src/Main.qml src/SettingsView.qml` clean (exit 0).
- Independent probes verified: launch cwd/terminal forwarding, single-click Settings switches, `settings` IPC focus, stale status clearing, resetSettings rescan, removing all file roots, Stay Awake subtitle updates, lock clearing/dismissal, calculator grouping/function args, bookmark URL port/query, clipboard preview boundary, worktree validation/rollback/sample no-write, and IPC error exit codes/fragmented writes.
- Fresh hidden-idle live daemon measurement (`build/omarchy-launcher serve --start-hidden`, real data, default tray, temp socket, 3 s settle): PSS `30,380 kB` (~29.7 MiB), RSS `71,620 kB` — under the `< 40 MiB` idle budget. Offscreen sample warm show/hide proxy (20 warmups + 60 measured): `frameSwapped` median `0.12 ms`, p95 `0.19 ms`.
- See [Performance](../PERFORMANCE.md) for methodology and caveats.

## Known follow-ups / intentional decisions
- **T3 Settings text inputs do not render a FocusRing** by design (flat borderless inputs rely on caret); buttons/rows/chips/nav controls keep `FocusRing`. The T3 checklist has been updated to match.
- EOF-terminated raw IPC clients are dispatch-only on `QLocalSocket`; normal CLI commands always send `\n` and receive replies.
- Full live Hyprland checklist (focus/visibility/100-cycle matrix), desktop-tool task baseline, and full synthetic everyday/large-index performance suite remain tracked in the roadmap/checklists.
