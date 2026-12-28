# Roadmap

[Project guide](../README.md) · [Feature map](FEATURES.md) · [Performance goals](PERFORMANCE.md)

Work in milestone order. Advance when the exit checks pass. Dates depend on the native UI experiment and feedback from daily use.

## M0 — Prove the panel

**In progress (ready for interactive Hyprland sign-off).** Determine whether a native Wayland palette can appear on the intended Hyprland monitor, accept immediate typing and disappear without disturbing the desktop.

- [x] Compile and verify an initial Blood `0.0.24` layer-shell prototype (archived in `experiments/blood-m0/`).
- [x] Benchmark Blood `0.0.24`, GTK4 (`gtk4-layer-shell`), and Qt Quick (`layer-shell-qt`) head-to-head. **Decision: shift UI to Qt Quick + `layer-shell-qt`** (`software` default, `gpu` optional). [Comparison and rationale](BLOOD-WAYLAND.md)
- [x] Scaffold the CMake + C++ / Qt Quick package (`CMakeLists.txt`, `bin/build`, `bin/test`), following Omarchy's live `colors.toml` theme and Hyprland `decoration:rounding`.
- [x] Draw the search field and eight sample rows (`src/Main.qml`, `src/backend.{h,cpp}`). Implement filtering, arrow selection, Enter, `Ctrl+K` action drawer, `Ctrl+Backspace`, `Ctrl+U`, `Ctrl+V`, and `Escape` step-back/dismiss, covered by `qmllint` and 8 passing unit + offscreen QML tests (`tests/launcher_tests.cpp`).
- [x] Add a toggle command over a user-private (`0600`) Unix socket (`serve`/`toggle`/`show`/`hide`/`status`/`stats`/`quit`/`probe`). Keep `SUPER + SPACE` (Omarchy menu) and `ALT + SPACE` (Spotlight) untouched.
- [x] Verify `omarchy-launcher` layer mapping (`428, 198, 680×492`, `layer-shell=true`) on live Hyprland (`eDP-1` @ `1.25×`) in both `software` and `gpu` modes, plus `probe` pass under Sway Pixman. [Results in Performance](PERFORMANCE.md#m0-toolkit-benchmark-and-hyprland-baseline)
- [ ] Run interactive Hyprland acceptance tests: fast typing, key repeat, paste, cancellation/focus restoration, lock and unlock, fullscreen apps, mixed scaling and display removal.

**Exit check** — Run 100 consecutive open, type and dismiss cycles on Hyprland. Lose zero characters, leave zero stuck keyboard grabs and restore the correct focus every time. Record visible latency distributions and sign off before moving to M1.

## M1 — Make the first project switch useful

Build the [Atlas demo](../README.md#the-first-demo) with running apps and two real worktrees.

- [ ] Read installed application entries and track open Hyprland windows. Distinguish focus from launch and expose a separate new-window action.
- [ ] Support explicit links between a worktree and its live editor and terminal windows. Display the branch and workspace. Start with one editor and terminal pair.
- [ ] Add a single Omarchy control, such as night light, with readable state and an explicit toggle.
- [ ] Exercise ranking, stable selection, instant cancellation and stale targets with repeatable fixtures.
- [ ] Try the same tasks with current desktop tools and save a baseline.

**Exit check** — Switch correctly in both directions between two worktrees with similar titles. Test a closed target and an ambiguous target. Open no duplicate windows or unintended applications. Complete all tasks offline.

## M2 — Ship a daily-use Omarchy alpha

- [ ] Add filename search across selected roots, bounded arithmetic, opt-in clipboard search, theme preview, network controls and settings.
- [ ] Add pins, resettable local ranking, source exclusions, data deletion and shortcut conflict detection.
- [ ] Choose a license before accepting contributions. Prepare an Arch package, setup guide, diagnostics and reversible uninstall. Keep the stock menu available.
- [ ] Run the [performance suite](PERFORMANCE.md) and the [five-person trial](VISION.md#how-to-validate-demand).

**Exit check** — Verify a fresh install and removal on a clean test account. Test with networking disabled, a busy indexer and a failed search source. Review a week of voluntary usage with participants. If fewer than three keep the shortcut, investigate the failed tasks before expanding the feature set.

## M3 — Discover live project context

- [ ] Infer worktree membership from supported editor and terminal integrations. Document evidence and ambiguity handling for each integration.
- [ ] Add ports, process inspection, terminal sessions, agent status and date filters. Require explicit confirmation to stop a process.
- [ ] Handle moved repositories, changed branches, detached sessions, restarted processes and unavailable integrations.
- [ ] Compare automatic discovery with explicit links on the same switching tasks.

**Exit check** — Demonstrate correct switching without pre-linking for supported integrations. When evidence is ambiguous, show choices. A missing integration must leave ordinary search working. Publish an uncut demo and a reproducible benchmark report.

## M4 — Open the platform

- [ ] Stabilize a versioned provider contract with examples, capability declarations, timeouts, cancellation and per-provider disable controls.
- [ ] Test the contract with browser tabs, GitHub pull requests, containers and project workflows. Make authenticated and network sources opt-in.
- [ ] Separate Omarchy-specific actions from generic Hyprland support. Test another Wayland environment and publish a capability matrix.

**Exit check** — An external developer can write and install a provider from the documentation. A slow or crashing provider cannot block typing, local results or dismissal. Test upgrades, permission changes and removal.

## Beyond M4

Revisit saved workspace restoration, an extension catalog, optional AI, shared workflows and paid services after measuring demand. Treat each as a separate product decision. Keep the local launcher useful without a subscription.
