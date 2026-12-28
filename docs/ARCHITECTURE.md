# Architecture

[Project guide](../README.md) · [UI stack decision](BLOOD-WAYLAND.md) · [Performance](PERFORMANCE.md)

The UI stack (**C++20 / Qt Quick + `layer-shell-qt`**, `QT_QUICK_BACKEND=software` default) and the single-process core below are implemented, including in-memory filename indexing, adaptive usage/ranking persistence (`usage.json`), inline calculator evaluation, and opt-in on-demand clipboard history reading. External provider isolation (M4), filesystem watching for file/app indexes, and any separate Rust service remain future or deferred proposals.

## From keystroke to action

1. A Hyprland binding (`ALT + SPACE`) sends a `toggle` request over a user-private (`0600`) Unix socket to the resident Qt Quick daemon. The Hyprland adapter captures the previously focused window before mapping the palette.
2. The layer-shell overlay (`680×520`) takes exclusive keyboard focus and draws the field and cached local suggestions immediately. Settings (`src/SettingsView.qml`) is lazy-loaded via `Loader { source: "qrc:/SettingsView.qml" }` only when opened.
3. Each edit increments the query generation. The in-process backend searches apps, open windows, worktrees, system controls, cached bookmarks, the in-memory file index, inline calculator evaluations, opt-in clipboard history (loaded on demand in clipboard mode and cleared from memory on dismiss/hide/disable), and opt-in Google search mode (direct search row plus live suggestions from the Google Suggest HTTPS endpoint, cleared on hide/dismiss/disable). Background bookmark and file rescans run on `QThreadPool` with atomic generation cancellation (`m_bookmarkScanGen`, `m_fileScanGen`).
4. Matching results are ranked deterministically with stable identities. Stale query updates are rejected via `applyQueryIfCurrent(query, generation)`. When the user manually navigates or background data refreshes, the selected identity is preserved across updates.
5. Enter executes the selected item's primary action (or opens the `Ctrl+K` action drawer when a target is ambiguous). Live window targets are rechecked before focus; missing targets prune stale links and report a status banner without auto-relaunching. On cancellation (`Escape`), the prior window is restored when it still exists and `restoreFocusOnCancel` is enabled.
6. No raw queries, window titles, or clipboard contents are logged.

## Component boundaries

| Component | Responsibility | Failure behavior |
| --- | --- | --- |
| Qt Quick UI (`src/Main.qml`, `src/SettingsView.qml`) | Layer-shell Wayland surface, search field, result rows, `Ctrl+K` action drawer, XDG app icons, lazy-loaded Settings view | Release keyboard focus on error/dismiss. Keep `SUPER + SPACE` stock menu usable. |
| Backend core (`src/backend.{h,cpp}`, `src/models.h`) | Query filtering, ranking, generation cancellation, stable selection, action dispatch, bookmark/settings coordination | Reject stale generations; show status banner on vanished targets without auto-relaunch. |
| IPC server (`src/ipc.{h,cpp}`, `src/main.cpp`) | User-private (`0600`) Unix socket under `$XDG_RUNTIME_DIR` (`serve`/`toggle`/`show`/`hide`/`settings`/`refresh`/`status`/`stats`/`quit`/`register-worktree`/`link-worktree`/`unlink-worktree`) | Bound incoming messages to 4096 bytes. Reject unknown commands safely. |
| Desktop apps adapter (`src/desktop_apps.{h,cpp}`) | Recursive XDG `.desktop` scanning, `Exec=` quote/field-code splitting, XDG icon URL resolution, window-class matching, `QProcess::startDetached` launch | First-dir-wins precedence including `Hidden`/`NoDisplay` overrides; no shell invocation. |
| Hyprland adapter (`src/hyprland.{h,cpp}`) | Direct `.socket.sock` IPC (`j/clients`, `j/activewindow`, Lua `hl.dsp.focus` + legacy fallback) and `.socket2.sock` debounced event stream | Bounded timeouts and reconnect loop; marks window search unavailable (`"Window search unavailable"`) when disconnected. |
| Worktree store (`src/worktree_store.{h,cpp}`) | Zero-subprocess `.git/HEAD` / `gitdir:` branch reads, `0600` atomic `worktrees.json` persistence (path/name/repo only), session-only live window links | Ignores persisted window IDs on load; prunes disappeared windows with a notice. |
| Omarchy controls (`src/omarchy_controls.{h,cpp}`) | Explicit allowlist wrapper for `omarchy-toggle-nightlight` (`--status` JSON + async toggle), `stay-awake`, and curated Omarchy commands (fixed static args, optional dismiss-before-run) | Hide/mark unavailable on error; no shell interpolation. |
| File index (`src/file_index.{h,cpp}`) | Compact in-memory UTF-8 arena (`pathArena` + `lowerNameArena`, capped at 100,000 entries, max depth 16, `NoSymLinks`, excluded hidden/dev/private dirs), built asynchronously on `QThreadPool` with `m_fileScanGen` cancellation; scanned at startup and on explicit/settings-triggered rescans (no filesystem watcher yet) | Never follows symlinks outside selected roots; cancels obsolete scans cleanly and keeps typing non-blocking. |
| Usage store (`src/usage_store.{h,cpp}`) | Atomic `0600` `$XDG_STATE_HOME/omarchy-launcher/usage.json` (max 256 items, 128 KiB limit, 14-day half-life frecency decay + up to 4 short query keys per item, 2 s debounced save) | Rejects oversized/invalid files, ignores `clip:`/`calc:` IDs, omits query text for bookmarks and clipboard mode, skips `GOOGLE` entries, and resets cleanly. |
| Calculator (`src/calculator.{h,cpp}`) | In-process bounded arithmetic, percentages, constants, math functions, base conversions, and common unit conversions (`=` prefix or clearly math-shaped input) | Pure local evaluation with no shell/subprocess; returns invalid cleanly on non-math queries. |
| Clipboard history (`src/clipboard_history.{h,cpp}`) | Opt-in (disabled by default) on-demand read-only parser for Omarchy's `$XDG_STATE_HOME/omarchy/clipboard-history.json` (bounded to 4 MiB / 200 items) | Clears in-memory items on hide/dismiss/disable/exit; never logs or persists clipboard contents. |
| Google search (`src/google_search.{h,cpp}`) | Opt-in (disabled by default) `gg <query>` mode: direct `https://www.google.com/search?q=...` row plus Google Suggest autocomplete over HTTPS (`suggestqueries.google.com`, 160 ms debounce, 2.5 s timeout, 64 KiB response cap, max 8 suggestions, manual redirects, stale-query cancellation, lazy `QNetworkAccessManager`). Uses structured argv/URL launching, never a shell. | Silently falls back to the direct search row on network/parse failure; cancels and clears in-memory suggestions on hide/dismiss/disable; never logs, persists, or records Google queries or suggestion IDs in usage state. |
| Bookmarks importer (`src/bookmarks.{h,cpp}`) | Auto-discovers Chromium & Gecko browsers (XDG, dotdirs, Flatpak, Snap, custom paths), deduplicates/ranks URLs, caches unchanged files, watches live changes (1 s debounce, bounded to 64 paths), loads `libsqlite3` dynamically via `QLibrary` only for Gecko DBs | Enforces bounded file/JSON/entry limits, safe `http`/`https` URL validation, read-only SQLite snapshots, and per-browser error reporting; never blocks typing. |
| Settings store (`src/settings_store.{h,cpp}`) | Atomic `0600` `settings.json` (v2 opt-out `disabledBrowsers` with v1 migration, calculator, file roots/prefix/global toggle, clipboard opt-in/prefix, emoji picker, Google search opt-in/prefix/suggestions toggle, adaptive ranking toggle, bookmark prefix, theme, radius, display, sources, behavior, up to 20 custom bookmark paths) | Validates/clamps all fields, rejects oversized files (>256 KiB), and falls back safely on invalid theme/browser IDs. |
| Theme engine (`src/theme.{h,cpp}`) | Live `colors.toml` watching, Hyprland `decoration:rounding`, built-in presets (`system`/`dark`/`light`/`reui`/`reui-dark`), installed Omarchy theme discovery, allowlisted `omarchy-theme-set` | Falls back safely to `system` palette on missing files or invalid slugs. |
| Optional future providers | Editor, terminal, browser, agent and remote integrations (M3/M4) | Isolate crashes and timeouts. Never hold up the first local result. |

Keep the single-process C++ core unless future benchmarks (e.g., 1M-file indexing) show a separate Rust service justifies the IPC boundary. Avoid shipping two permanent implementations.

For IPC and action safety, communicate through a user-private (`0600`) Unix socket under `$XDG_RUNTIME_DIR` with bounded messages/results. Use opaque action IDs and structured arguments. Never interpolate query text into a shell command.

## Search and ranking

- Normalize text for matching while preserving original names and paths for display. Prefer exact names, then word prefixes, then fuzzy matches.
- Use pins, current project, recent successful choices and frequency to break close ties. Keep a deterministic final tie-breaker and make ranking resettable.
- Prefer a relevant running window over a generic launch result. Distinguish multiple live windows by branch, workspace or path. Never merge two worktrees solely because they have the same repository name.
- Keep a bounded set of highest-ranked results per source. Do expensive previews only after selection. Stop obsolete work promptly.

## Project identity

Use the canonical worktree directory as the initial local project key. Keep repository identity, current branch, window handles, terminal sessions and listening processes as separate attributes. Branch names can change and several repositories can all have a branch named `main`.

| Evidence | Behavior |
| --- | --- |
| User linked a live window to a worktree | Prefer it after validating the window still exists and belongs to the same session |
| Supported editor reports the exact worktree directory | Offer a direct switch when the match is unique |
| Terminal integration reports a directory under the worktree | Offer the matching session with its path visible |
| Only a similar title, branch name or port is known | Show candidates and ask the user to choose |
| Previous window or process disappeared | Remove the stale association and refresh, without relaunching automatically |

Do not persist live window IDs across logins. Before stopping a process, recheck its identity and ownership and show the exact target in a confirmation. Reject stale actions when a port or process ID has been reused.

## Storage and privacy

Use XDG configuration for settings (`$XDG_CONFIG_HOME/omarchy-launcher/settings.json` and `$XDG_CONFIG_HOME/omarchy-launcher/worktrees.json`, both written atomically with `0600` permissions) and XDG state for adaptive usage ranking (`$XDG_STATE_HOME/omarchy-launcher/usage.json`, written atomically with `0600` permissions, resettable, max 256 items / 128 KiB). The launcher does not maintain its own SQLite database; `libsqlite3` is loaded dynamically via `QLibrary` solely for read-only snapshots of external Gecko `places.sqlite` bookmark files. Keep active windows, bookmark indexes, the compact UTF-8 file index, and session worktree links in memory.

Hyprland windows update via the `.socket2.sock` event stream (35 ms debounce, 2 s reconnect loop). Bookmark profiles are watched with `QFileSystemWatcher` (1 s debounce, bounded to 64 paths) and re-parsed incrementally using `(mtimeMs, size, walMtimeMs, walSize)` caching. Theme `colors.toml` is also watched with `QFileSystemWatcher`. File indexing and desktop `.desktop` scanning do not yet have filesystem watchers; they run at startup and on explicit or settings-triggered rescans. The file index excludes hidden dotfiles and private/generated directories by default and uses `QDir::NoSymLinks` so it never follows symlinks outside selected roots.

Keep clipboard history disabled by default (`clipboardEnabled = false`). When enabled, load Omarchy's existing `$XDG_STATE_HOME/omarchy/clipboard-history.json` read-only on demand (4 MiB / 200 items limit) without persisting another copy, and clear in-memory items on hide, dismiss, disable, or exit. Explain whose data a clear action affects. Never log clipboard text, queries, tokens, file contents or sensitive titles; `usage.json` skips `clip:`/`calc:` IDs and omits query text for bookmarks and clipboard mode. Clear visible private information on screen lock.

Keep Google search disabled by default (`googleSearchEnabled = false`); typing its prefix while off shows an explicit opt-in row that can enable it with Enter or open Settings. Live suggestions can be disabled independently (`googleSuggestionsEnabled`). When enabled, only the typed query is sent to Google Suggest with a short debounce; suggestions are bounded, timeout-limited, cancelled when the query changes, not written to `usage.json`, and cleared from memory on hide, dismiss, lock, disable, or exit. The launcher remains fully usable offline: the direct search row always opens the user's browser and failures never block local results.

## Extensions and network access

A provider receives only the minimum input for its declared task. Enforce time and output limits, make every provider removable and keep network sources off until enabled. Separate processes help contain crashes. They still inherit user permissions unless sandboxed. Document the actual isolation guarantees and require trusted providers until permissions can be enforced. Defer an open catalog until there is a review and revocation process.
