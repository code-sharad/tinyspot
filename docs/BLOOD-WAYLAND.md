# Native Wayland UI Decision

[Project guide](../README.md) · [Performance plan](PERFORMANCE.md)

## Decision — Updated to Qt Quick + `layer-shell-qt` (2026-12-28)

After benchmarking **Blood `0.0.24`**, **GTK4 (`gtk4-layer-shell`)**, and **Qt Quick (`layer-shell-qt`)** head-to-head in M0, we **switched the UI stack from Blood to C++ / Qt Quick (`QML` + `layer-shell-qt`)**, defaulting to `QT_QUICK_BACKEND=software` (with `--backend gpu` supported).

The original Blood `0.0.24` prototype is archived in [`experiments/blood-m0/`](../experiments/blood-m0/) for reference.

### Why Qt Quick won

- **Performance:** Fastest cold start (`59.8 ms` vs `215.8 ms` Blood), fastest warm open to `frameSwapped` (`0.55 ms` p95 software / `1.36 ms` p95 GPU vs `1.38 ms` Blood submit-only / `11.04 ms` GTK4), lowest private dirty memory (`11.9 MiB` vs `26.9 MiB` Blood), and 5 threads.
- **Reliability & fallback:** Works cleanly under Pixman software rendering (Blood failed with no wgpu adapter), ships Wayland IME and Linux screen reader / AT-SPI support out of the box.
- **Ecosystem fit:** Matches Omarchy's own native C++ / Qt Quick apps (`qt6-base`, `qt6-declarative`, `qt6-wayland`, `layer-shell-qt` are preinstalled), follows `colors.toml` and Hyprland `decoration:rounding` live, builds in ~3–4 s (incremental ~1 s), and packages cleanly on Arch.

---

## Historical evaluation — Blood `0.0.24` (archived)

Initially we chose **Blood** using its native `pkg/ui` package. The notes below capture what we tested before switching.

## What we verified

1. **Minimal layer-shell probe & renderer check (`./scripts/smoke-sway.sh`)** — Passed `blood check`, compiled with Blood `0.0.24` and opened under isolated headless Sway (`WLR_RENDERER=gles2`, `/dev/dri/renderD128`). `WAYLAND_DEBUG=client` confirmed `zwlr_layer_shell_v1.get_layer_surface(..., 3, "omarchy-launcher")`, `set_keyboard_interactivity(1)` (Exclusive), `ack_configure`, and clean `destroy()` with exit `0`. Under Sway's `pixman` renderer, wgpu initialization failed cleanly with exit `2` and printed an actionable stderr diagnostic.
2. **Surface reuse lifecycle trace (`hide` mode)** — Verified with `WAYLAND_DEBUG=client` across repeated `show`/`hide` IPC calls: hiding emits `wl_surface.attach(nil, 0, 0)` (unmapping the surface and releasing focus); showing again replays `set_keyboard_interactivity(1)` and receives a fresh `ack_configure`.
3. **Linux modifier mapping (`pkg/ui/linux/shell_linux.c`)** — Verified from Blood `v0.0.24` source that physical **Ctrl** maps to `MOD_PRIMARY` (`1`, represented as `ui.Mods { cmd: true }` in `ui.View.key`), **Shift** to `2`, **Alt** to `4`, and physical **Super/Logo** to `MOD_SUPER` (`8`, `ctrl: true`). `Ctrl+K` delivers lowercase `'k'` (`107`) with `MOD_PRIMARY`.
4. **Headless state and scene tests (`./scripts/test.sh`)** — All 11 tests passed, covering filtering, ranking, wrapping navigation, `Ctrl+K` drawer open/filter/Escape step-back, `Ctrl+Backspace`, Unicode text, `Ctrl+V` paste normalization, 100 simulated open/type/dismiss cycles, percentile math, and headless `ui.Scene` rendering.
5. **Runtime library note** — The compiled binary links `libwgpu_native.so`; `./scripts/run.sh` prepends `$HOME/.local/blood/wgpu/lib` to `LD_LIBRARY_PATH`. For packaging/bindings without a wrapper, install `libwgpu_native.so` on the system loader path or link with an rpath.

Live Hyprland behavior (focus restoration across real clients, fullscreen apps, fractional scaling at 1.25x, lock/unlock, display removal, IME/composed input, and screen reader gaps) remains to be tested interactively.

### Minimal probe for reproduction

Create a temporary Blood package named `probe` with entry `probe.main`. In its package manifest, declare the dependency below, then run `blood pkg lock`. Use a development session where testing exclusive keyboard focus is safe.

```blood
Dep { name: "ui", source: .Blood, allow_ffi: true, allow_callbacks: ["blood_ui_live_relayout_cb"] }
```

```blood
namespace probe

pub fn main() -> u8 {
    provide { ui.WindowHost, ui.WaylandHost } {
        let win = ui.Window.open_layer(640.0, 360.0, "Probe", .Dark, .FloatingPanel { focus: .Activating }, ui.WaylandOptions { layer: .Some(.Overlay), keyboard: .Exclusive })
        if !win.is_open() { return 2 }
        defer win.close()
        if !win.uses_layer_shell() { return 3 }
        return 0
    }
}
```

Run `blood check` and `blood build -o probe`. Run the binary with `WAYLAND_DEBUG=client` in the test compositor. Exit 0 means an active layer surface, 2 means open failed and 3 means the window opened without layer-shell. For the successful test, Sway used `WLR_BACKENDS=headless`, `WLR_RENDERER=gles2` and `WLR_RENDER_DRM_DEVICE=/dev/dri/renderD128`. Select the actual render device for the test host.

### Build notes for this machine

The local Clang install needs its own library directory on the loader path. The test build used Bubblewrap to temporarily expose user-local tools at the paths Blood expects. These are process-local mappings. No system directories were changed.

| Local input | Location inside the test build |
| --- | --- |
| `~/.local/blood/clang23/usr/bin` | `/usr/local/bin` |
| `~/.local/blood/wgpu/include` | `/usr/local/include` |
| `~/.local/blood/wgpu/lib` | `/usr/local/lib` |

Prepend `/usr/local/bin` to the build PATH, set `LD_LIBRARY_PATH` to `$HOME/.local/blood/clang23/usr/lib:/usr/local/lib` and point `BLOOD_CC` to an executable shell wrapper that runs `exec clang -DUI_LINUX_HAS_WGPU=1 "$@"`. Outside that build environment, include `$HOME/.local/blood/wgpu/lib` in the test binary’s library path. Keep these settings scoped to the build and test commands.

## Window behavior to implement

- Use `.FloatingPanel` with activating focus on the `.Overlay` layer. Blood’s `.OverlayHud` forces keyboard input off. The [0.0.24 Wayland source](https://github.com/anomalyco/blood/blob/v0.0.24/pkg/ui/window/wayland.blood) documents this distinction and the fallback to an ordinary desktop window.
- Start centered with no edge anchors and an exclusive zone of zero. This leaves tiled windows in place. Check placement against the focused monitor, including mixed scales and disconnected outputs. Blood’s output index is registry order, so never assume it equals a Hyprland monitor ID.
- Request exclusive keyboard input only while the user has explicitly opened the palette. On Escape, activation, lock or teardown, release the surface promptly. On cancel, verify that the old window receives input. On activation, verify that the chosen target receives it.
- Try keeping the process and search data warm between activations. Compare preserving a hidden panel against recreating the surface. Reject any approach that keeps focus while hidden or delays the first character.
- Present the search field and cached rows together. Keep the field fixed as results change. Paint only visible rows plus a small buffer. Skip motion when reduced motion is enabled.
- If layer-shell or renderer initialization fails, release focus, exit cleanly and give a diagnostic. Preserve the stock menu shortcut throughout testing.

## Compatibility risks

The [versioned UI documentation](https://github.com/anomalyco/blood/blob/v0.0.24/pkg/ui/README.md) lists missing Wayland input method support and Linux screen reader support. Test direct Unicode input, paste, composed text and assistive technology separately. Track missing functionality publicly before a broad release. Explore an upstream fix or a small native integration when required.

For 0.0.24, verify the version-specific modifier mapping for physical Ctrl and Super on Linux. Test real Ctrl+K in a text field. Match the shortcut visible to users even if the toolkit uses a different internal name.

The Linux renderer depends on Vulkan and wgpu-native v29. This machine already has a user-local Blood install, Clang 23 and wgpu headers and libraries under `~/.local/blood/`. The probe exposed those dependencies to the compiler in an isolated build environment. A clean Arch build and runtime dependency check are still needed before packaging. Test lower-end integrated GPUs separately and report graphics memory alongside process memory.
