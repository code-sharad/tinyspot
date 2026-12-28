# Architecture

[Project guide](../README.md) · [UI stack decision](BLOOD-WAYLAND.md) · [Performance](PERFORMANCE.md)

The UI stack (**C++20 / Qt Quick + `layer-shell-qt`**, `QT_QUICK_BACKEND=software` default) and the single-process M1 architecture below are implemented. Filename indexing, ranking persistence, and external provider isolation remain future proposals.

## From keystroke to action

1. A Hyprland binding (`ALT + SPACE`) sends a `toggle` request over a user-private (`0600`) Unix socket to the resident Qt Quick daemon. The Hyprland adapter captures the previously focused window before mapping the palette.
2. The layer-shell overlay (`680×520`) takes exclusive keyboard focus and draws the field and cached local suggestions immediately. Settings (`src/SettingsView.qml`) is lazy-loaded via `Loader { source: "qrc:/SettingsView.qml" }` only when opened.
3. Each edit increments the query generation. The in-process backend searches apps, open windows, worktrees, system controls, and cached bookmarks (when prefix mode or global bookmark search is enabled). Background bookmark rescans run on `QThreadPool` with generation cancellation (`m_bookmarkScanGen`).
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
| Omarchy controls (`src/omarchy_controls.{h,cpp}`) | Explicit allowlist wrapper for `omarchy-toggle-nightlight` (`--status` JSON + async toggle) | Hide/mark unavailable on error; no shell interpolation. |
| Bookmarks importer (`src/bookmarks.{h,cpp}`) | Auto-discovers Chromium & Gecko browsers (XDG, dotdirs, Flatpak, Snap, custom paths), deduplicates/ranks URLs, caches unchanged files, watches live changes, loads `libsqlite3` dynamically via `QLibrary` only for Gecko DBs | Enforces bounded file/JSON/entry limits, safe `http`/`https` URL validation, read-only SQLite snapshots, and per-browser error reporting; never blocks typing. |
| Settings store (`src/settings_store.{h,cpp}`) | Atomic `0600` `settings.json` (v2 opt-out `disabledBrowsers` with v1 migration, prefix, theme, radius, display, sources, behavior, up to 20 custom bookmark paths) | Validates/clamps all fields, rejects oversized files (>256 KiB), and falls back safely on invalid theme/browser IDs. |
| Theme engine (`src/theme.{h,cpp}`) | Live `colors.toml` watching, Hyprland `decoration:rounding`, built-in presets (`system`/`dark`/`light`), installed Omarchy theme discovery, allowlisted `omarchy-theme-set` | Falls back safely to `system` palette on missing files or invalid slugs. |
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

Use XDG configuration for settings (`$XDG_CONFIG_HOME/omarchy-launcher/settings.json` and `$XDG_CONFIG_HOME/omarchy-launcher/worktrees.json`, both written atomically with `0600` permissions), state for optional preferences and learning, and cache for rebuildable indexes. Keep active windows, bookmark indexes, and session worktree links in memory. Bookmark profiles are watched with `QFileSystemWatcher` and re-parsed incrementally using `(mtimeMs, size, walMtimeMs, walSize)` caching; Gecko `places.sqlite` databases are snapshotted read-only using dynamically loaded `libsqlite3`. Future file indexing should scan selected directories incrementally, exclude private/generated directories by default, and avoid following symlinks outside selected roots.

Keep clipboard history disabled by default. Prefer reading an existing history provider on explicit request over collecting another copy. Explain whose data a clear action affects. Never log clipboard text, queries, tokens, file contents or sensitive titles. Clear visible private information on screen lock.

## Extensions and network access

A provider receives only the minimum input for its declared task. Enforce time and output limits, make every provider removable and keep network sources off until enabled. Separate processes help contain crashes. They still inherit user permissions unless sandboxed. Document the actual isolation guarantees and require trusted providers until permissions can be enforced. Defer an open catalog until there is a review and revocation process.
