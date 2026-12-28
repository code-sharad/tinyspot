# M0 — Prove the panel

- **Date:** 2026-12-28
- **Status:** Closed (user confirmed `software` mode felt snappier than `gpu`; `--backend software` kept as default)
- **Related docs:** [Roadmap](../ROADMAP.md#m0--prove-the-panel) · [UI Stack Decision](../BLOOD-WAYLAND.md) · [Performance](../PERFORMANCE.md)

## Goal

Determine whether a native Wayland layer-shell palette can appear on the intended Hyprland monitor, accept immediate typing, and disappear cleanly without disturbing the desktop.

## What was built & decided

1. **Initial Blood `0.0.24` prototype (archived)**
   - Kept in `experiments/blood-m0/` (`main.blood`, `model.blood`, `model_tests.blood`, `panel.blood`, `view.blood`, build/run/smoke/bench scripts).
   - Verified `zwlr_layer_shell_v1` overlay mapping and exclusive keyboard interactivity under headless Sway (`gles2`); failed cleanly under Pixman (no wgpu adapter).

2. **Head-to-head toolkit benchmark (headless Sway, `680×492` overlay)**

   | Toolkit | Binary | Cold ready | Cold 1st frame | Warm open (med / p95) | PSS / PrivDirty / RSS | Threads | Pixman fallback |
   | --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
   | **Qt Quick (software)** | 42.6 KiB | **59.8 ms** | 4.5 ms | **0.32 / 0.55 ms** | 34.6 / 11.9 / 65.4 MiB | **5** | **PASS** |
   | **Qt Quick (GPU)** | 42.6 KiB | 96.8 ms | 51.0 ms | 0.75 / 1.36 ms | 62.3 / 36.5 / 122.2 MiB | 12 | **PASS** |
   | Blood 0.0.24 (wgpu) | 1,633.7 KiB* | 215.8 ms | 3.95 ms | 0.34 / 1.38 ms | 38.0 / 26.9 / 82.8 MiB | 10 | FAIL |
   | GTK4 (default GPU) | 31.4 KiB | 109.1 ms | 273.2 ms | 2.77 / 11.04 ms | 59.7 / 44.8 / 94.3 MiB | 11 | **PASS** |
   | GTK4 (cairo) | 31.4 KiB | 69.0 ms | — | 3.35 / 11.24 ms | **22.6 / 11.0** / 49.5 MiB | 6 | **PASS** |

   *\*Plus external `libwgpu_native.so` and GPU VRAM outside PSS.*

   **Decision:** Move the UI to **C++20 / Qt Quick + `layer-shell-qt`**, defaulting to `QT_QUICK_BACKEND=software` (`--backend gpu` kept selectable).

3. **Qt Quick M0 scaffold (`02568af`)**
   - Build & test scripts: `CMakeLists.txt`, `bin/build`, `bin/test`.
   - Core source: `src/main.cpp`, `src/Main.qml`, `src/backend.{h,cpp}`, `src/ipc.{h,cpp}`, `src/theme.{h,cpp}`, `src/resources.qrc`.
   - Features: 8 sample rows, search filtering, arrow navigation, Enter, `Ctrl+K` action drawer, `Ctrl+Backspace`, `Ctrl+U`, `Ctrl+V`, `Escape` step-back/dismiss, live Omarchy `colors.toml` theme following, Hyprland `decoration:rounding`, and user-private (`0600`) Unix socket IPC (`serve`/`toggle`/`show`/`hide`/`status`/`stats`/`quit`/`probe`).
   - Tests: `tests/launcher_tests.cpp` (unit + offscreen QML checks).

4. **Repository guardrails**
   - `02568af`: Added `AGENTS.md` and `.gitignore`.
   - `a456770`, `c8721ce`: Refined model-routing guidance in `AGENTS.md` (later moved to `docs/AGENT-WORKFLOW.md`).

## Verification

- **Live Hyprland layer mapping (`eDP-1`, `1920×1080@60`, `1.25×` scale):** verified at `428, 198, 680×492`, `namespace: omarchy-launcher`.
  - `software` (default): **9.18 ms** cold 1st frame, **1.32 ms** med warm `frameSwapped`, **37.8 MiB** idle PSS (hidden/warm), Pixman Sway probe **PASS**.
  - `gpu`: **45.78 ms** cold 1st frame, **0.83 ms** med warm `frameSwapped`, **62.8 MiB** idle PSS (hidden/warm).
- **Offscreen tests & lint:** `tests/launcher_tests.cpp` passed with zero warnings and zero QML runtime warnings.

## Sign-off & carried-forward items

- User confirmed `software` mode felt snappier than `gpu` on the target Hyprland machine → `--backend software` confirmed as default and M0 closed to kick off M1.
- Full interactive edge-case matrix carries forward as regression checks alongside M1: fast typing, key repeat, paste, cancellation/focus restoration, lock and unlock, fullscreen apps, mixed scaling, display removal, and 100 consecutive open/type/dismiss cycles.
