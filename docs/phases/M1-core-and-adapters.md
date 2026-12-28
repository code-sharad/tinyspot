# M1 — Core and adapters

- **Date:** 2026-12-28
- **Status:** In progress (committed as `ca9dc1e`; follow-up icons, bookmarks, themes & settings documented in [bookmarks-settings-and-icons.md](bookmarks-settings-and-icons.md); live Hyprland exit verification pending)
- **Related docs:** [Roadmap](../ROADMAP.md#m1--make-the-first-project-switch-useful) · [Architecture](../ARCHITECTURE.md) · [Features](../FEATURES.md)

## Goal

Build the Atlas switching demo with real installed applications, live Hyprland windows, explicit worktree-to-window links, and a real allowlisted Omarchy control (`night-light`), with deterministic ranking, stable selection, cancellation focus restore, and stale-target safety.

## What changed

### Roadmap & status updates
- `docs/ROADMAP.md`: Closed M0 (`--backend software` default confirmed snappier than `gpu`) and marked M1 **In progress**.
- `README.md`: Updated status line to reflect M0 closed / M1 in progress.

### Locked contracts (coordinator / main model)
- `src/models.h` — Shared structs: `ItemAction`, `Entry`, `DesktopApp`, `HyprlandWindow`, `WorktreeEntry`, `NightLightState`.
- `src/desktop_apps.h` — `DesktopApps` static API.
- `src/hyprland.h` — `HyprlandAdapter` IPC, event stream, focus/restore, and test-injection API.
- `src/worktree_store.h` — `WorktreeStore` persistence, git branch reader, and session-only link API.
- `src/omarchy_controls.h` — `OmarchyControls` allowlisted Night Light API.

### Isolated adapter implementations (zero new dependencies)
Implemented in parallel using `flash` subagents (substituting for `deepseek-v4.1-flash`, since built-in subagent calls cannot select external providers):

- `src/desktop_apps.cpp`
  - Scans `$XDG_DATA_HOME/applications` and `$XDG_DATA_DIRS/*/applications` recursively (`sub/tool.desktop` → `sub-tool`), deduplicating first-dir-wins (recording seen IDs even when `Hidden=true`/`NoDisplay=true` so user overrides mask system entries).
  - Parses `[Desktop Entry]` only, enforces `Type=Application`, `Hidden`, `NoDisplay`, `OnlyShowIn`/`NotShowIn` (`Hyprland`, `Omarchy`, `wlroots`).
  - Splits `Exec=` with quote/escape handling and field-code stripping (`%f/%F/%u/%U/...`, `%%` → `%`) without shell invocation.
  - Matches windows case-insensitively against `wmClass`, desktop ID, program basename, app name, and reverse-DNS suffix (`com.mitchellh.ghostty` → `ghostty`).
  - Launches apps directly via `QProcess::startDetached` (terminal apps resolved via `xdg-terminal-exec`, `ghostty`, `foot`, `kitty`, `alacritty`).
- `src/hyprland.cpp`
  - Direct `QLocalSocket` IPC to `.socket.sock` (`j/clients`, `j/activewindow`, `dispatch focuswindow`, `dispatch workspace`) with bounded timeouts (120 ms connect, 150 ms write, 250 ms read loop). No subprocesses or shell.
  - Event stream on `.socket2.sock` with 35 ms debounced refresh and 2000 ms reconnect.
  - Strict `^0x[0-9a-fA-F]+$` address normalization/validation.
  - Captures prior active window before mapping, re-validates targets before focus, and restores prior window on cancel.
  - Logs no window titles or queries.
- `src/worktree_store.cpp`
  - Zero-subprocess git branch detection reading `.git/HEAD` or worktree `.git` `gitdir:` pointer files (including relative paths and `detached@<7-chars>`).
  - Atomic `QSaveFile` JSON persistence at `$XDG_CONFIG_HOME/omarchy-launcher/worktrees.json` with `0600` permissions — stores **only** canonical path, name, and repo label (never live window IDs or branches; ignores any injected window IDs on load).
  - Session-only `editor`/`terminal` window links with `pruneStaleLinks()` emitting human-readable closed-window notices.
- `src/omarchy_controls.cpp`
  - Explicit allowlist wrapper for `omarchy-toggle-nightlight` (`/usr/share/omarchy/bin/omarchy-toggle-nightlight`, `/usr/bin/omarchy-toggle-nightlight`, or `PATH`).
  - Parses `--status` JSON (`{"enabled":bool,"temperature":int|null}`).
  - Runs async `QProcess` directly (no shell), triggers status refresh after toggle, guards `FailedToStart`/`finished` against double-completion, and exposes offline test mode.

### Backend, IPC, CLI, and UI integration
- `src/backend.h`, `src/backend.cpp`
  - Added `Backend::Mode::Live` (daemon default) alongside `Backend::Mode::Sample` (`--sample` and M0 regression tests).
  - Distinguishes **Focus** (1 matching window) vs **Launch** (0 windows) vs **Choose** (2+ ambiguous windows: Enter opens the `Ctrl+K` action drawer instead of guessing or duplicating).
  - Shows worktrees with branch, workspace, canonical path, explicit link/unlink actions, and open-folder/copy-path actions.
  - Closed/stale targets fail gracefully with a status banner, prune stale links, keep the palette open, and never auto-relaunch.
  - Added `applyQueryIfCurrent(q, generation)` for stale query-generation rejection.
  - Added `setWorktreeConfigPathForTest(path)` so unit tests never touch real `~/.config/omarchy-launcher/worktrees.json`.
  - **Bug fixed during testing:** `recomputeFilter()` originally preserved `prevId` whenever `!q.isEmpty()`, which kept `app:beta` selected even after typing `beta win`. Fixed to preserve `prevId` only when `preserveSelection` is true (manual selection movement or background live refreshes), so typing naturally promotes the highest-ranked match.
- `src/ipc.cpp` — Bounded incoming IPC messages to `4096` bytes; removed redundant single-packet buffer property write.
- `src/main.cpp` — Defaulted daemon to `Mode::Live`, started Hyprland event stream, added `--sample`, `refresh`, `register-worktree`, `link-worktree`, and `unlink-worktree` IPC subcommands.
- `src/Main.qml` — Added `APP` badge color (`#a6e3a1`), status/warning banner bound to `backend.statusBanner`, `backend.emptyMessage` (`"Window search unavailable"` / `"No matching windows"`), and dynamic `M1`/`M0` footer tag.
- `CMakeLists.txt` — Registered `omarchy_launcher_m1_tests`.

### Tests
- `tests/m1_tests.cpp` — 9 QtTest cases covering:
  - `.desktop` parsing, `Exec=` splitting, XDG precedence masking, reverse-DNS matching.
  - Hyprland JSON parsing, `mapped:false` filtering, strict address validation.
  - Worktree git branch detection (repo, worktree pointer, detached HEAD), `0600` session-only persistence, stale-link pruning.
  - Night Light status JSON parsing and offline toggle.
  - Bidirectional Atlas two-worktree switching (`fix-login` editor ↔ `main` editor ↔ `fix-login` terminal) and closed-editor stale link fallback with zero unintended launches.
  - Focus vs Launch (`Alt+N` new window) vs Ambiguous target (`Choose` opens drawer, zero duplicates).
  - Stable selection across live window insertion, stale query-generation rejection, Escape prior-window restoration, offline Hyprland fallback, and vanished-window focus failure.

## Verification

- `./bin/test` (Release, `-Wall -Wextra -Wpedantic`, zero compiler warnings):
  - `omarchy_launcher_tests` — **PASS** (`0.11 s`)
  - `omarchy_launcher_m1_tests` — **PASS** (`9 passed, 0 failed`, `0.09 s`; minor pre-existing stderr line `QFSFileEngine::open: No file name specified` noted during run)
- `/usr/lib/qt6/bin/qmllint src/Main.qml` — exit `0` (only pre-existing `unqualified` warnings on C++ context properties `theme` and `backend`).
- Release binary size: `build/omarchy-launcher` **530 KiB**.
- `./build/omarchy-launcher --help` verified.
- Note: `AGENTS.md` and `docs/AGENT-WORKFLOW.md` already had external changes on disk during this phase and were left untouched at that step.

## Bug fixes during live Hyprland testing (2026-12-28)

1. **Hyprland 0.57.2 Lua dispatch syntax (`src/hyprland.cpp`)**
   - Selecting **Focus** on a running window (`brave-origin` on workspace 2) failed with:
     `Hyprland focuswindow failed: error: 3 [string "return hl.dispatch(focuswindow address:0x560a..."]:1: ')' expected near 'address'`
   - Root cause: Hyprland 0.57.2 with Lua config expects `hl.dsp.focus({ window = "address:0x..." })` / `hl.dsp.focus({ workspace = "<id>" })` instead of legacy `focuswindow address:...` / `workspace <id>`.
   - Fix: Switched `focusWindow()` and `dispatchWorkspace()` to send `hl.dsp.focus(...)` first (with `norm` strictly validated to `^0x[0-9a-fA-F]+$`), keeping legacy `focuswindow`/`workspace` fallback for older non-Lua Hyprland builds, and normalizing error replies to a single line. Verified live `hyprctl dispatch 'hl.dsp.focus({ window = "address:0x..." })'` returns `ok`.
2. **Status banner & row overflow (`src/backend.cpp`, `src/Main.qml`)**
   - Multi-line error strings overflowed the fixed `28 px` status banner, and long row titles/subtitles could push past `RowLayout` bounds.
   - Fix: Sanitized `Backend::setStatusBanner()` with `.simplified()`, gave the banner dynamic height (`Math.max(28, bannerText.implicitHeight + 10)`), `clip: true`, `wrapMode: Text.Wrap`, `maximumLineCount: 2`, and `elide: Text.ElideRight`. Added `Layout.minimumWidth: 0` to `ColumnLayout`/text items in both result and action delegates and `Layout.fillWidth: false` on the verb pill.
   - Re-verified `./bin/test` (`2/2` passed, `0.19 s`, zero warnings) and `/usr/lib/qt6/bin/qmllint --unqualified disable src/Main.qml` (exit `0`, zero warnings).

## Remaining for M1 exit check (outside sandbox)

Hyprland IPC sockets are unreachable inside the sandbox, so live verification still needs to be run on the host:

1. Start daemon (`./build/omarchy-launcher serve --start-hidden &`), register two real Atlas worktrees, link editor/terminal addresses from `hyprctl clients -j`, and test bidirectional switching plus closed/ambiguous targets.
2. Measure warm hidden idle PSS (`/proc/<pid>/smaps_rollup`) against the `< 40 MiB` budget and compare `stats` (`frameSwapped` proxy) against the M0 baseline (`37.8 MiB`, `1.32 ms` med).
3. Save a baseline comparison of the same tasks using current desktop tools.
4. Run the M0-carried 100-cycle interactive desktop matrix (lock/unlock, fullscreen, mixed scaling, display removal).
