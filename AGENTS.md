# AGENTS.md

Rules for every coding session in `omarchy-launcher` (C++20 / Qt Quick + `layer-shell-qt`, `QT_QUICK_BACKEND=software` default).

## Context pointers

- **`docs/ROADMAP.md`** — Read before picking milestone work or marking a milestone complete.
- **`docs/PERFORMANCE.md`** — Read before editing hot paths, rendering, memory layout, or running benchmarks.
- **`docs/ARCHITECTURE.md`** — Read before changing IPC schemas, ranking, worktree/project identity, privacy boundaries, or provider contracts.
- **`docs/BLOOD-WAYLAND.md`** — Read before questioning the Qt Quick + `layer-shell-qt` UI stack or `--backend` default.

## Model routing

- **Main / coordinator / final gate:** Gemini Helium (High) first; if exhausted, fall back to GPT-6.2 Sol or GPT-6.3 Astra.
- **Subagent / swarm leaf worker:** `deepseek-v4.1-flash` (via OpenCode Go when `opencode` is installed and configured). When using built-in Antigravity subagent or `/swarm` tools that cannot select external providers, use `flash` and state the substitution explicitly.

### Keep on the main model

- `layer-shell-qt` focus, keyboard interactivity, key-repeat, and focus-restoration fixes.
- Hot-path matching/ranking algorithms and QML rendering loops.
- Cross-cutting contract edits across `CMakeLists.txt`, `src/backend.h`, `src/ipc.h`, and `src/Main.qml`.
- Adding Qt modules, external dependencies, or background threads.
- Final integration, live Hyprland verification, and benchmark sign-off.

### Delegate to leaf workers

- Isolated parsers/adapters written against locked headers (e.g., `.desktop` entries, `hyprctl` JSON parsing, allowlisted Omarchy controls).
- Synthetic fixture generators and focused unit tests in `tests/`.
- Doc updates, stale-reference audits, and benchmark log summaries.
- Read-only review passes (warnings, hot-path allocations, thread/PSS impact, stale-target races).

## Contract-first dispatch

Use a single model for 1–2 file edits; spawn a subagent for one independent side task; use `/swarm` when a milestone splits into 3+ independent slices.

1. **Lock the contract first.** Main model writes `.h` interfaces, structs, IPC/action schemas, failure behavior, and acceptance criteria before spawning workers. Done when every worker can implement its slice without inventing shared types.
2. **Isolate ownership.** Assign one writer per file. Run parallel swarm writers in isolated git `share` or `branch` workspaces; keep `CMakeLists.txt`, `src/backend.h`, `src/ipc.h`, and `src/Main.qml` under coordinator control.
3. **Execute and verify each slice.** Every worker runs `./bin/test` and reports failures, warnings, and any added allocations or dependencies.
4. **Integrate and gate.** Main model reviews every diff, resolves integration, runs the verification gates below, and commits cohesive verified slices.

## Verification and quality gates

Every completed change satisfies every applicable check below:

- **Build & offscreen tests:** `./bin/test` passes with zero warnings (`-Wall -Wextra -Wpedantic`, Release build).
- **QML lint:** When any `*.qml` file changes, `/usr/lib/qt6/bin/qmllint src/Main.qml` passes cleanly.
- **Memory budget (`< 40 MiB` idle PSS):** Baseline warm hidden PSS on Hyprland software mode is `37.8 MiB` (~`2.2 MiB` headroom). Any change affecting startup, dependencies, caching, data models, or UI must record before/after PSS (`smaps_rollup` / `stats`) and verify it stays within budget or documents the regression for approval.
- **Latency budgets:** Local matching `< 5 ms p95`, typing response `< 25 ms p95`, warm open `< 30 ms p95` (baseline `1.32 ms` med on Hyprland software mode), idle CPU `< 0.1%`. Check warm `frameSwapped` timing after UI/model/startup changes; avoid full model resets and avoidable heap churn on query updates.
- **Desktop & security invariants:**
  - Keep the IPC socket user-private (`0600`) under `$XDG_RUNTIME_DIR` with bounded messages/results.
  - Use opaque action IDs and structured arguments; pass query text strictly as data (no shell interpolation).
  - Restrict Omarchy actions to explicit allowlists.
  - Leave stock shortcuts (`SUPER + SPACE`, `ALT + SPACE`) untouched.
- **Input & focus safety:** Preserve query-generation cancellation, stable selected identity across updates, and prior-window focus restoration on cancel. Verify zero lost keys and zero stuck grabs on live Hyprland before closing UI/focus changes.
- **Diff hygiene:** Inspect `git diff` across all touched files before finishing; keep changes scoped to the task and remove scratch artifacts.
