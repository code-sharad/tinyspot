# AGENTS.md

Rules for every coding session in `tinyspot` (C++20 / Qt Quick + `layer-shell-qt`, `QT_QUICK_BACKEND=software` default).

## Context pointers

- **`docs/ROADMAP.md`** — Read before picking milestone work or marking a milestone complete.
- **`docs/PERFORMANCE.md`** — Read before editing hot paths, rendering, memory layout, or running benchmarks.
- **`docs/ARCHITECTURE.md`** — Read before changing IPC schemas, ranking, worktree/project identity, privacy boundaries, or provider contracts.
- **`docs/BLOOD-WAYLAND.md`** — Read before questioning the Qt Quick + `layer-shell-qt` UI stack or `--backend` default.

## Interaction design

Read [Interaction design](docs/INTERACTION-DESIGN.md) before designing, changing or reviewing any user-facing behavior, including backend changes that affect what people see or can activate. Follow its rules across all surfaces. Use [Tinycast UI](docs/TINYCAST-UI.md) for visual styling. For intentional behavior changes, update the guide and affected tests or checklists in the same change. Report which interaction paths you verified and any gaps.

## Parallel work

When using multiple agents, agree on shared interfaces, failure behavior, and acceptance criteria before dispatch. Give each file one writer. Keep shared build, backend, IPC, and QML integration under one owner. Review the combined diff and run the applicable verification checks after integration.

For model preferences and examples of work that can be split, see [Agent workflow](docs/AGENT-WORKFLOW.md).

## Verification and quality gates

Every completed change satisfies every applicable check below:

- **Build & offscreen tests:** `./bin/test` passes with zero warnings (`-Wall -Wextra -Wpedantic`, Release build).
- **QML lint:** For changes to `src/Main.qml`, `src/SettingsView.qml`, or `src/PreviewPane.qml`, run `/usr/lib/qt6/bin/qmllint --unqualified disable src/Main.qml src/SettingsView.qml src/PreviewPane.qml`. The exception covers context properties supplied by C++. The offscreen QML test still checks runtime warnings.
- **Memory budget:** For changes that can affect resident memory, compare combined idle PSS before and after on the same workload and backend, with the warm panel hidden. Read `Pss:` from `/proc/<pid>/smaps_rollup` for the launcher and any helpers it ships. Report any regression against the < 40 MiB target.
- **Latency:** For changes that can affect responsiveness, compare before and after using [the benchmark method](docs/PERFORMANCE.md). Use `stats` for internal timing comparisons and label `frameSwapped` results as a proxy. Use compositor presentation feedback or a calibrated recording for visible latency claims.
- **Desktop & security invariants:**
  - Keep the IPC socket user-private (`0600`) under `$XDG_RUNTIME_DIR` with bounded messages/results.
  - Use opaque action IDs and structured arguments; pass query text strictly as data (no shell interpolation).
  - Restrict Omarchy actions to explicit allowlists.
  - Leave the stock Omarchy menu shortcut (`SUPER + SPACE`) untouched (`ALT + SPACE` is assigned to `tinyspot`).
- **Input & focus safety:** Preserve query-generation cancellation, stable selected identity across updates, and prior-window focus restoration on cancel. Run the [live Hyprland checklist](docs/HYPRLAND-CHECKLIST.md) before closing changes to panel input, focus, or visibility.
- **Diff hygiene:** Inspect `git diff` across all touched files before finishing; keep changes scoped to the task and remove scratch artifacts.
- **Feature commits:** After completing a feature and passing its applicable verification checks, create a Git commit with a descriptive message. Stage only the changes that belong to that feature.
