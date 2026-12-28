# Roadmap

[Project guide](../README.md) · [Feature map](FEATURES.md) · [Performance goals](PERFORMANCE.md)

Work in milestone order. Advance when the exit checks pass. Dates depend on the native UI experiment and feedback from daily use.

## M0 — Prove the panel

**Closed (2026-12-28).** Qt Quick + `layer-shell-qt` with `--backend software` default confirmed snappier than `--backend gpu` on live Hyprland and passed build, offscreen tests, layer mapping, and Pixman probe. Ongoing edge-case matrix (lock/unlock, fullscreen, mixed scaling, display removal, 100-cycle automated capture) carries forward as regression checks alongside M1.

- [x] Compile and verify an initial Blood `0.0.24` layer-shell prototype (archived in `experiments/blood-m0/`).
- [x] Benchmark Blood `0.0.24`, GTK4 (`gtk4-layer-shell`), and Qt Quick (`layer-shell-qt`) head-to-head. **Decision: shift UI to Qt Quick + `layer-shell-qt`** (`software` default, `gpu` optional). [Comparison and rationale](BLOOD-WAYLAND.md)
- [x] Scaffold the CMake + C++ / Qt Quick package (`CMakeLists.txt`, `bin/build`, `bin/test`), following Omarchy's live `colors.toml` theme and Hyprland `decoration:rounding`.
- [x] Draw the search field and eight sample rows (`src/Main.qml`, `src/backend.{h,cpp}`). Implement filtering, arrow selection, Enter, `Ctrl+K` action drawer, `Ctrl+Backspace`, `Ctrl+U`, `Ctrl+V`, and `Escape` step-back/dismiss, covered by `qmllint` and 8 passing unit + offscreen QML tests (`tests/launcher_tests.cpp`).
- [x] Add a toggle command over a user-private (`0600`) Unix socket (`serve`/`toggle`/`show`/`hide`/`status`/`stats`/`quit`/`probe`). Keep `SUPER + SPACE` (Omarchy menu) and `ALT + SPACE` (Spotlight) untouched.
- [x] Verify `tinyspot` layer mapping (`428, 198, 680×492`, `layer-shell=true`) on live Hyprland (`eDP-1` @ `1.25×`) in both `software` and `gpu` modes, plus `probe` pass under Sway Pixman. [Results in Performance](PERFORMANCE.md#m0-toolkit-benchmark-and-hyprland-baseline)
- [x] User confirmed `software` mode feels snappier than `gpu` on the target Hyprland machine; keep `--backend software` as the default.

**Exit check** — M0 signed off for M1 kickoff with `--backend software` default (`1.32 ms` med warm `frameSwapped`, `37.8 MiB` idle PSS). Re-run full 100-cycle interactive desktop matrix (lock/unlock, fullscreen, mixed scaling, display removal) during M1 live verification.

## M1 — Make the first project switch useful

**In progress.** Core adapters, UI, real XDG app icons, curated Omarchy controls, tray integration, and unit/offscreen tests are implemented (see [M1 changelog](phases/M1-core-and-adapters.md), [Bookmarks, settings & icons](phases/bookmarks-settings-and-icons.md), [Search features & themes](phases/search-features-and-themes.md), and [Bug-fix pass & tray](phases/bug-fix-pass-and-tray.md)). Fresh hidden idle PSS (29.7 MiB) and offscreen warm `frameSwapped` proxy are recorded in [Performance](PERFORMANCE.md); full live Hyprland exit verification and a desktop-tool task baseline comparison remain.

- [x] Read installed application entries (with real XDG icon URL resolution) and track open Hyprland windows. Distinguish focus from launch and expose a separate new-window action (`Alt+N`) and ambiguous-target chooser.
- [x] Support explicit session-only links between a worktree and its live editor and terminal windows. Display the branch, canonical path, and workspace.
- [x] Add a single Omarchy control (`night-light`) with readable status JSON and an explicit allowlisted toggle.
- [x] Exercise ranking, stable selection, instant query-generation cancellation, and stale targets with repeatable unit/offscreen fixtures (`tests/m1_tests.cpp`).
- [ ] Run live Hyprland verification across real editors/terminals, re-measure idle PSS/latency, and try the same tasks with current desktop tools to save a baseline.

**Exit check** — Switch correctly in both directions between two worktrees with similar titles. Test a closed target and an ambiguous target. Open no duplicate windows or unintended applications. Complete all tasks offline.

## M2 — Ship a daily-use Omarchy alpha

- [ ] Add filename search across selected roots, bounded arithmetic, opt-in clipboard search, theme preview/cancel rollback, network controls, and full settings. *(Early slices landed: calculator, filename index, bounded file previews in dedicated file search, clipboard history with bounded image/text previews, multi-browser bookmarks, emoji picker, opt-in Google search/suggestions, adaptive ranking, curated Omarchy/power commands, tray controls, live theme picker/presets + Omarchy apply, and lazy-loaded Settings with Search tab — see [Bookmarks, settings & icons](phases/bookmarks-settings-and-icons.md), [Search features & themes](phases/search-features-and-themes.md), [File previews](phases/file-previews.md), [Clipboard previews](phases/clipboard-previews.md), and [Bug-fix pass & tray](phases/bug-fix-pass-and-tray.md). Remaining: theme cancel-rollback preview, network/Wi-Fi controls.)*
- [ ] Add pins, full data deletion/export, shortcut editor and conflict detection. *(Early slices landed: resettable local ranking and per-source/browser/file-search exclusions.)*
- [ ] Prepare an Arch package, setup guide, diagnostics and reversible uninstall. Keep the stock menu available.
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
