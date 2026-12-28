# Omarchy Launcher

**Find the right window, file, command or project in a few keystrokes. Pick up where you left off.**

Omarchy Launcher is the working name for a keyboard-first search and action palette for Omarchy and Hyprland. The UI uses **C++ / Qt Quick (`QML` + `layer-shell-qt`)** on native Wayland, selected after benchmarking against Blood `0.0.24` and GTK4 in M0.

**Status** · M0 closed (Qt Quick + `layer-shell-qt`, `--backend software` default confirmed snappier than `gpu` on live Hyprland). **M1 core adapters/UI and early M2 search slices implemented**, December 2026 — live adapters, XDG app icons, multi-browser bookmarks, calculator, filename index, opt-in clipboard history, emoji picker, opt-in Google search/suggestions, adaptive ranking, curated Omarchy/power commands, ReUI/T3/frosted themes, lazy-loaded Settings (`Ctrl+,`), and a lightweight tray icon are implemented and covered by 5 passing test suites. Fresh hidden-idle PSS is **29.7 MiB** (under the 40 MiB target); full live Hyprland exit verification and a desktop-baseline task comparison remain.

## Try the launcher

```bash
# Configure, build (Release), and run unit + offscreen QML tests
./bin/test

# Run the resident daemon in live mode (defaults to --backend software; also supports --backend gpu)
# A StatusNotifierItem tray icon starts automatically; pass --no-tray to disable it.
./build/omarchy-launcher serve --start-hidden

# Use --sample for the M0 8-row regression dataset
./build/omarchy-launcher serve --sample --start-hidden

# In another terminal (or press ALT + SPACE, bound in ~/.config/hypr/bindings.lua / tray left-click):
./build/omarchy-launcher toggle
./build/omarchy-launcher settings
./build/omarchy-launcher refresh
./build/omarchy-launcher stats
./build/omarchy-launcher quit

# Register and link worktrees against the running daemon
./build/omarchy-launcher register-worktree /path/to/repo Atlas
./build/omarchy-launcher link-worktree /path/to/repo editor 0x...
./build/omarchy-launcher unlink-worktree /path/to/repo editor

# Standalone layer-shell probe
./build/omarchy-launcher probe --backend software
```

## The first demo

You have two branches of Atlas open, each in a different editor window. Press the launcher shortcut and type `atl`. The first result reads **Atlas · fix-login · workspace 4**. Enter takes you to that editor. Open the launcher again and press `Ctrl+K` on Atlas to reach the terminal for the same worktree. No duplicate windows, no manual workspace setup.

## Project guide

| Document | What it answers |
| --- | --- |
| [Vision](docs/VISION.md) | Who would switch, why they would stay and how the project could grow |
| [Features and interactions](docs/FEATURES.md) | What each query does, keyboard behavior and release scope |
| [Roadmap](docs/ROADMAP.md) | Milestones, acceptance checks and the first engineering tasks |
| [Phase changelogs](docs/phases/README.md) | Per-phase context logs, decisions, files touched and verification results |
| [UI stack decision](docs/BLOOD-WAYLAND.md) | Why we benchmarked Blood, GTK4, and Qt Quick and moved to Qt Quick + `layer-shell-qt` |
| [Tinycast UI/UX profile](docs/TINYCAST-UI.md) | Current palette and Settings design: geometry, monochrome alpha ramp, popovers, calculator card, emoji grid and interaction mapping |
| [ReUI design system](docs/REUI-DESIGN.md) | Historical reui.io UI analysis (palette, typography, radius, spacing, motion, components) and the built-in ReUI Light/Dark themes |
| [T3 Code UI/UX checklist](docs/T3-UI-CHECKLIST.md) | T3 Code design principles, the built-in **T3 Code Dark** theme palette, and concrete interaction/accessibility checks for `Main.qml` and `SettingsView.qml` |
| [Architecture](docs/ARCHITECTURE.md) | Search, ranking, project identity, data boundaries and extensions |
| [Performance](docs/PERFORMANCE.md) | Latency and memory goals, head-to-head toolkit benchmarks and Hyprland results |

## Decisions so far

- **Chosen** — Omarchy first, native Wayland UI in **C++20 / Qt Quick + `layer-shell-qt`**, `QT_QUICK_BACKEND=software` by default (with `--backend gpu` option), single-process C++ core with live Omarchy theme following and presets (`system`/`dark`/`light`/`reui`/`reui-dark`/`t3-dark` + installed Omarchy themes) unified on the Tinycast floating-palette layout (`750×475`, glass popovers, lead card, emoji grid, grouped Settings), local search (apps/windows/worktrees/files/calculator/bookmarks/emoji/opt-in clipboard/opt-in Google), adaptive ranking, multi-browser bookmarks (with dynamic `libsqlite3` loading for Gecko profiles), allowlisted Omarchy/power controls, a lightweight `Qt6::DBus` tray icon, and a high performance bar.
- **Archived** — The original Blood `0.0.24` M0 prototype lives in [`experiments/blood-m0/`](experiments/blood-m0/) for reference.
- **Proposed** — Split out a separate Rust search service only if benchmarks justify the IPC boundary.
- **Open** — Product name, license, first supported editor and terminal pair for M3 auto-discovery, and exact public launch scope.

Start with [M0 in the roadmap](docs/ROADMAP.md#m0--prove-the-panel). Update the roadmap when a milestone passes and record the evidence alongside it.
