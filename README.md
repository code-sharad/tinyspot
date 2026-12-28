# Omarchy Launcher

**Find the right window, file, command or project in a few keystrokes. Pick up where you left off.**

Omarchy Launcher is the working name for a keyboard-first search and action palette for Omarchy and Hyprland. The UI uses **C++ / Qt Quick (`QML` + `layer-shell-qt`)** on native Wayland, selected after benchmarking against Blood `0.0.24` and GTK4 in M0.

**Status** · M0 closed (Qt Quick + `layer-shell-qt`, `--backend software` default confirmed snappier than `gpu` on live Hyprland). **M1 in progress**, December 2026.

## Try the M0 prototype

```bash
# Configure, build (Release), and run unit + offscreen QML tests
./bin/test

# Run the resident daemon (defaults to --backend software; also supports --backend gpu)
./build/omarchy-launcher serve --start-hidden

# In another terminal (or press ALT + SPACE, bound in ~/.config/hypr/bindings.lua):
./build/omarchy-launcher toggle
./build/omarchy-launcher stats
./build/omarchy-launcher quit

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
| [Architecture](docs/ARCHITECTURE.md) | Search, ranking, project identity, data boundaries and extensions |
| [Performance](docs/PERFORMANCE.md) | Latency and memory goals, head-to-head toolkit benchmarks and Hyprland results |

## Decisions so far

- **Chosen** — Omarchy first, native Wayland UI in **C++ / Qt Quick + `layer-shell-qt`**, `QT_QUICK_BACKEND=software` by default (with `--backend gpu` option), live Omarchy theme following, local search, and a high performance bar.
- **Archived** — The original Blood `0.0.24` M0 prototype lives in [`experiments/blood-m0/`](experiments/blood-m0/) for reference.
- **Proposed** — Start M1 with an in-process C++ core before splitting out a separate Rust service (only split if benchmarks justify the IPC boundary).
- **Open** — Product name, license, default shortcut, first supported editor and terminal, and exact public launch scope.

Start with [M0 in the roadmap](docs/ROADMAP.md#m0--prove-the-panel). Update the roadmap when a milestone passes and record the evidence alongside it.
