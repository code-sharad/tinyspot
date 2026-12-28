# Performance and search quality

[Project guide](../README.md) · [Roadmap](ROADMAP.md) · [Blood UI](BLOOD-WAYLAND.md)

The ambition is to be among the fastest Linux launchers in everyday use. **The targets below are proposed engineering goals.** See the [M0 toolkit benchmark and Hyprland baseline](#m0-toolkit-benchmark-and-hyprland-baseline) for measured M0 results and [Post-M0 live check](#post-m0-live-check-2026-12-28) for the current hidden-idle memory and warm-toggle proxy; the full synthetic everyday/large-index benchmark suite has not been run yet.

## Initial targets

Use the 95th percentile (p95) for interactive latency. That means at least 95% of measured attempts should meet the target on the declared reference setup.

| Metric | Target | Measurement boundary |
| --- | --- | --- |
| Warm open | < 30 ms p95 | Shortcut event to first presented frame with a ready input field and usable suggestions |
| Local matching | < 5 ms p95 | Search service receiving the query to producing the top 10 apps, windows and projects |
| Typing response | < 25 ms p95 | Key event to presentation of the updated local result list |
| Idle CPU | < 0.1% of one core on average | Five quiet minutes with the panel closed and indexing complete |
| Idle memory | < 40 MiB combined PSS | UI, service and shipped helpers on the everyday dataset, panel closed after warm use |
| Large index | 1 million filenames | Complete indexing, retrieve known matches and keep app and window search responsive |
| Input and focus | Zero lost keys or stuck grabs | 100 rapid open, type and dismiss cycles on the target desktop |

Record cold startup, time to first relevant filename, full index size, graphics memory, peak memory and energy use separately. Set budgets for these after getting a baseline. A million-file index and a warm GPU renderer may challenge the memory target. Publish results for both workloads. Do not hide a miss by excluding a helper process.

## File preview requirements

Dedicated file- and clipboard-search previews are a bounded optional enhancement. They must never delay input, opening or dismissal, and layout stays compact outside dedicated file/clipboard search.

| Metric | Target |
| --- | ---: |
| Warm launcher opening | < 30 ms p95 |
| Local matching | < 5 ms p95 |
| Typing response | < 25 ms p95 |
| Hidden idle memory | < 40 MiB PSS |
| Additional hidden idle memory | Ideally < 1 MiB |
| Ordinary image preview | < 150 ms p95 |
| Cached preview | < 16 ms |
| Additional idle CPU when hidden | Effectively zero |

Enforced implementation budgets (tests and constants in `src/file_preview.{h,cpp}`):

| Parameter | Budget |
| --- | --- |
| Thumbnail resolution | 384 × 384 maximum, aspect preserved |
| Decoded image cache | 2 MiB LRU shared by file and clipboard images (current decoded thumbnails counted by `QImage::sizeInBytes()`) |
| Text excerpt cache | 64K chars (~128 KiB worst-case UTF-16; file/clipboard snippets cap at 4096 chars / 120 lines) |
| Total cache entries | 128 (metadata/text/folder/unsupported entries included) |
| Concurrent workers | 1 dedicated `QThreadPool` worker |
| Pending requests | 1 latest-wins slot; obsolete results discarded by generation |
| Selection debounce | 70 ms |
| Text preview read | 16 KiB maximum from disk; clipboard text excerpt is bounded from in-memory history text with no disk read/temp file; rendered excerpt capped for UI responsiveness |
| Temporary decoder memory | 32 MiB encoded image cap, 10,000 px side / 12M px source cap (~48 MiB RGBA), `QImageReader` allocation limit 64 MB; oversized/corrupt files fall back to icon + metadata |
| Persistent disk cache | None |
| Background work when hidden | None scheduled; pending requests cancel and in-flight results are discarded |
| Filesystem watching | None; selection change is the refresh point |
| Clipboard previews | Shared worker/cache with file previews; clipboard images use the same decoder caps; clipboard text is read from bounded in-memory history only; all clipboard preview state/cache clears with clipboard memory, lock, hide, dismiss, disable, or leaving clipboard mode |

## File preview measurements (2026-12-28)

**Preview latency (offscreen software, Release, default 70 ms debounce).** 24 distinct 1920×1080 JPEG fixtures (gradient + random lines), 8 text fixtures, then 100 cache-hit alternations. Timing is selection change to loaded preview state (`imageReady`/`textReady`), so it includes debounce and decode.

| Case | Samples | Median | p95 | Max | Target |
| --- | ---: | ---: | ---: | ---: | ---: |
| Ordinary image preview | 24 | 78.2 ms | **81.2 ms** | 81.4 ms | < 150 ms p95 |
| Text preview | 8 | 71.8 ms | 74.8 ms | 74.8 ms | — |
| Cached image preview | 100 | **3 µs** | **3 µs** | 17 µs | < 16 ms |

Cache enforcement after the run: **1,990,656 bytes** decoded images (≤ 2,097,152), 14 total entries (≤ 128), 34 worker runs. Cached selection returned synchronously without spawning a worker.

**Clipboard preview latency (offscreen software, Release, default 70 ms debounce).** 24 distinct 1920×1080 JPEG clipboard images, 8 in-memory clipboard text entries, then 100 cached image/text alternations through the shared service.

| Case | Samples | Median | p95 | Max | Target |
| --- | ---: | ---: | ---: | ---: | ---: |
| Clipboard image preview | 24 | 78.2 ms | **83.1 ms** | 83.4 ms | < 150 ms p95 |
| Clipboard text preview | 8 | 71.8 ms | 72.9 ms | 72.9 ms | — |
| Cached clipboard image/text | 100 | **4 µs** | **4 µs** | 11 µs | < 16 ms |

Cache enforcement after the clipboard run: **1,990,656 bytes** decoded images (≤ 2,097,152), 14 entries (≤ 128), 34 worker runs; clipboard cache is the same shared budget, not additive.

**Clipboard-preview hidden memory comparison (same session/workload/backend, alternating runs).** Live hidden median PSS **36,564 kB** before vs **36,633 kB** after (under 40 MiB); Private_Dirty median **20,566 → 19,824 kB** (no regression). Offscreen sample hidden median PSS **37,964 kB** before vs **37,183 kB** after; Private_Dirty **18,940 → 18,338 kB**. The clipboard extension adds no idle worker and shares existing preview structures; total PSS includes shared file-backed pages that vary with page cache.

**Live Hyprland layer check (isolated live daemon, software backend, fixture roots in temp XDG config).** Compact panel mapped at `750×475`; typing `f ` expanded to `1000×475` and re-centered; `tinyspot stats` reported `previews=2`, `preview_p95_us=81228`; second `Escape` returned to `750×475`; `hide` unmapped the layer; daemon log contained only the `ready:` line. This checks layer mapping, resizing and preview execution; full interactive visual review and compositor presentation timing remain to run on the desktop.

**Regression comparison against the pre-preview build (`main`, same session/workload/backend, alternating runs).**

| Workload / metric | Before | After | Delta |
| --- | ---: | ---: | ---: |
| Live hidden PSS (3 alternating pairs, median) | 27,950 kB (27.3 MiB) | 28,515 kB (27.8 MiB) | +565 kB (+0.55 MiB) |
| Live hidden Private_Dirty | 19,240 kB | 19,492 kB | +252 kB (+0.25 MiB) |
| Offscreen sample hidden PSS (3 pairs, median) | 28,064 kB (27.4 MiB) | 28,643 kB (28.0 MiB) | +579 kB (+0.57 MiB) |
| Offscreen sample hidden Private_Dirty | 17,896 kB | 18,156 kB | +260 kB (+0.25 MiB) |
| Hidden CPU (live, 5 s quiet) | — | **0 ticks** | effectively zero |
| Offscreen sample 80 show/hide cycles hidden PSS (2 pairs) | 34,781–34,855 kB | 36,049–36,154 kB | +~1.2 MiB; both under 40 MiB |
| Offscreen sample warm open proxy (`frameSwapped`) | 118–122 µs med / 166–441 µs p95 | 117–127 µs med / 189–470 µs p95 | no regression; well under 30 ms |
| Local matching, 250 apps + 50,000 filenames, 720 queries (3 runs) | 2.09–2.66 ms p95 | 2.23–2.25 ms p95 | no regression; under 5 ms |
| Live typing proxy, normal search (100-char bursts) | 4.7–5.3 ms med / 8.7–10.6 ms p95 | 4.5–4.7 ms med / 8.5–11.0 ms p95 | no regression; under 25 ms |
| Live typing proxy, file mode with preview pane (100-char bursts) | n/a | 5.3–6.3 ms med / 12.3–22.5 ms p95 | under 25 ms p95; occasional single-frame max ~25–32 ms |

Notes: PSS includes shared file-backed pages and shifts with page cache and other running processes; Private_Dirty shows the private working-set delta (~0.25 MiB fresh for file previews; no regression for the clipboard extension). The lazy-loaded preview pane and moving `QImageReader` setup into the worker keep fresh hidden memory near the pre-feature baseline. Full 100-cycle focus/input checklist and compositor presentation feedback remain unverified for this change.

## Test cases

Use synthetic data with a fixed generation seed and a versioned expected answer set. Publish the fixture generator and exact commands with the first results.

1. **Panel only.** Eight fixed results and no search service. Toggle, immediately type `atl`, navigate and dismiss. Repeat with a focused terminal and a fullscreen client.
2. **Everyday desktop.** 250 applications, 40 windows, 20 projects and 50,000 filenames. Include two Atlas worktrees, duplicate basenames, non-Latin names, different keyboard layouts and queries with no matches.
3. **Large workspace.** One million filenames across nested folders. Run queries during a full rebuild, incremental file changes and a warm index. Verify that an excluded directory contributes no results.
4. **Stress.** Type and erase rapidly. Deliver earlier results out of order. Delay an optional provider by two seconds, disconnect the compositor adapter and close the selected target just before Enter.
5. **Complete tasks.** Focus a browser, find a recent PDF, switch to a specific branch and reach its terminal. Measure shortcut to correct target focus, count keystrokes and record wrong targets, duplicates and abandoned attempts.

## Measurement method

- Record the revision, release build flags, toolkit (`Qt`/`layer-shell-qt`), renderer backend, hardware, power profile, compositor, display refresh rate, scaling, active sources and index state. Start with the Omarchy development machine and repeat on a lower-end integrated GPU.
- Separate a fresh process, a warm resident process and first use after login. Keep filesystem cache state documented. Report fresh index creation separately.
- For warm runs, use 20 untimed warmups and at least 200 measured attempts per scenario. Report sample size, median, p95, p99 and failures. Keep failed attempts visible alongside timing statistics.
- Use a monotonic clock for internal events. Measure visible response using compositor presentation feedback where available or a calibrated high-speed recording with an input marker. Label timing that ends at buffer submission as a proxy. Validate focus with an immediate typed character.
- At 60 Hz each frame is about 16.7 ms. Report visible frame counts and refresh rates alongside milliseconds. A sub-5 ms match can still feel slow after a missed frame.
- Sample process PSS from Linux `smaps_rollup` and CPU time over the same interval. Report GPU allocations separately where measurable. Record measurements for the visible, hidden and fully closed panel states.
- Keep a labeled set of short prefixes, typos and ambiguous names. Report the fraction with the intended result first and in the top three. Track incorrect actions separately. A fast wrong selection fails the task.

## Comparisons and release decisions

Compare equivalent tasks on the stock Omarchy menu, Omarchy Spotlight, Walker and Vicinae where supported. Use the same machine, data, warm state, enabled sources and display settings. Describe configuration differences and mark unavailable tasks as unsupported. Alternate run order. Publish anonymized raw samples and scripts with any public speed claim.

Investigate any new input loss, wrong-window activation, stuck focus or crash before release. Recheck repeatable latency or memory regressions against the last comparable build. If a target proves unrealistic, record the measurements and user impact before changing it.

## M0 toolkit benchmark and Hyprland baseline

### Head-to-head toolkit comparison (headless Sway, 2026-12-28)

Matching `680×492` `zwlr_layer_shell_v1` overlay palettes (`set_keyboard_interactivity(1)`, 8 sample rows, search bar, footer hints, Unix socket IPC), run under isolated headless Sway (`WLR_RENDERER=gles2`, 1280×720) on Intel Iris Xe (`0x8086:0x46a6`, i5-12500H); 20 warmups + 200 measured show/hide cycles + 5 s idle wait.

| Toolkit | Binary | Cold ready | Cold 1st show/frame | Warm open (med / p95) | PSS / PrivDirty / RSS | Threads | Idle CPU | Pixman fallback |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| **Qt Quick (software)** | 42.6 KiB | **59.8 ms** | 4.5 ms | **0.32 / 0.55 ms** | 34.6 / 11.9 / 65.4 MiB | **5** | 0.000% | **PASS** |
| **Qt Quick (GPU)** | 42.6 KiB | 96.8 ms | 51.0 ms | 0.75 / 1.36 ms | 62.3 / 36.5 / 122.2 MiB | 12 | 0.000% | **PASS** |
| Blood 0.0.24 (wgpu) | 1,633.7 KiB* | 215.8 ms | 3.95 ms | 0.34 / 1.38 ms† | 38.0 / 26.9 / 82.8 MiB | 10 | 0.000% | FAIL (no adapter) |
| GTK4 (default GPU) | 31.4 KiB | 109.1 ms | 273.2 ms | 2.77 / 11.04 ms | 59.7 / 44.8 / 94.3 MiB | 11 | 0.000% | **PASS** |
| GTK4 (cairo) | 31.4 KiB | 69.0 ms | — | 3.35 / 11.24 ms | **22.6 / 11.0** / 49.5 MiB | 6 | 0.000% | **PASS** |

*\*Plus external `libwgpu_native.so` and GPU VRAM outside PSS. †Blood measured `set_visible(true)` + submit; GTK4 measured `after-paint`; Qt6 measured `frameSwapped` (stricter, includes render completion).*

### Live Hyprland check (real `tinyspot` Qt Quick binary)

Measured on 2026-12-28 on `eDP-1` (`1920×1080@60`, `1.25×` fractional scale, logical `1536×864`), 10 warmup show/hide cycles + measured show to `frameSwapped`, layer verified via `hyprctl layers` at `428, 198, 680×492`, `namespace: tinyspot`.

| Build and host | Backend | Cold 1st frame | Warm `frameSwapped` med | PSS (hidden/warm) | Pixman Sway probe |
| --- | --- | ---: | ---: | ---: | --- |
| Qt Quick 6.12.1 + `layer-shell-qt` 6.8.3 (215 KiB Release) | **`software` (default)** | **9.18 ms** | **1.32 ms** (1,316 µs) | **37.8 MiB** (38,734 KiB) | **PASS** (exit 0) |
| Qt Quick 6.12.1 + `layer-shell-qt` 6.8.3 (215 KiB Release) | `gpu` | 45.78 ms | **0.83 ms** (828 µs) | 62.8 MiB (64,262 KiB) | — |

*(Earlier archived Blood `0.0.24` 100-cycle Sway baseline: `hide` mode 0.54 ms med / 0.82 ms p95 / 36.7 MiB PSS vs `recreate` mode 63.20 ms med / 72.55 ms p95 / 32.8 MiB PSS. Source kept in `experiments/blood-m0/`.)*

**Note (post-M0):** The table above reflects the M0 baseline (`215 KiB` binary, `680×492`, sample mode). Current code adds live adapters, XDG icons, multi-browser bookmarks, calculator, filename index, clipboard history, emoji picker, Google search, adaptive ranking, curated Omarchy commands, ReUI/T3 themes with frosted glass, lazy-loaded Settings (`680×520`), and the StatusNotifierItem tray icon. `SettingsView.qml` stays lazy-loaded, bookmark/file scans run asynchronously on `QThreadPool`, and `libsqlite3` is dynamically loaded via `QLibrary`; the current Release binary is **1,685,456 bytes (~1,646 KiB)** on disk.

### Post-M0 live check (2026-12-28)

**Environment:** same development machine (Hyprland 0.57.2, `eDP-1` `1920×1080@60`, `1.25×` fractional scale, logical `1536×864`), Qt 6.12.1 + `layer-shell-qt` 6.8.3, `--backend software`, binary **1,685,456 bytes (~1,646 KiB)**, final bug-fix pass (`3af62a9` + tray icon `df053cf`).

| Check | Result | Method / caveats |
| --- | --- | --- |
| Hidden idle PSS (live data, default tray) | **29.7 MiB** (`30,380 kB` PSS; RSS `71,620 kB`; Private_Dirty `13,860 kB`) | Fresh `serve --start-hidden` on the live Wayland session with real user settings/data, temp socket, 3 s settle while hidden, read from `/proc/<pid>/smaps_rollup`. Under the `< 40 MiB` target. |
| Warm show/hide latency proxy | **0.12 ms median / 0.19 ms p95** (`opens=80`, `max=8,232 µs`) | Isolated `--sample --start-hidden --no-tray` daemon on `QT_QPA_PLATFORM=offscreen`, 20 warmups + 60 measured show/hide cycles via IPC, reading `stats`. This is the internal `frameSwapped` proxy (includes buffer submission, not compositor presentation feedback); live visible presentation latency has not been re-measured in this pass. |
| Offscreen sample hidden PSS | `33,870 kB` PSS (`76,480 kB` RSS) | Same offscreen sample daemon after 80 show/hide cycles. |

**Decision:** Default to **Qt Quick + `layer-shell-qt` with `QT_QUICK_BACKEND=software`**, keeping `--backend gpu` selectable if future in-panel effects ever warrant it. Hyprland compositor layer rules can provide blur/shadows/rounding even in software mode.

### Tinycast UI profile check (2026-12-28)

The Tinycast floating-palette redesign (`feat/tinycast-uiux`, `750×475`) changes QML layout and startup scene size and adds `QtQuick.Shapes` stroke icons, the superellipse panel path, the footer strip/unified Options panel and a clipped list viewport; see [TINYCAST-UI.md](TINYCAST-UI.md#verification-notes-2026-12-28) for method notes and the live layer check.

| Check | Result |
| --- | --- |
| Offscreen sample hidden PSS (fresh / after 80 cycles) | **29,920 kB / 35,919 kB** (pre-Tinycast after-cycles baseline 33,870 kB; +2.0 MiB, still under 40 MiB) |
| Warm show/hide `frameSwapped` proxy (20 warmups + 60 measured, `opens=80`) | **0.137 ms median / 0.631 ms p95**, max 9.65 ms |
| Isolated live Wayland hidden PSS (single instance, real data, temp socket, `--no-tray`) | Tinycast **40,750 kB** (39.8 MiB; RSS 78,564 kB) vs `master` **38,090 kB** (37.2 MiB; RSS 74,896 kB): +2.6 MiB regression; under the 40 MiB target in this session (PSS is sensitive to shared mappings) |
| Live layer mapping | `omarchy-launcher` overlay level 3 on `eDP-1`, `750×475` |

The earlier 30,550 kB live figure was measured while another launcher instance shared library pages, which deflates per-process PSS; isolated single-instance comparison is recorded above. Full live interactive checklist and compositor presentation feedback remain to be run on the desktop.

### Icon antialiasing check (2026-12-28)

The software scene graph's `QSGSoftwareInternalRectangleNode` paints rounded gradient tiles/borders with aliased edges (the gradient fill path disables antialiasing), and `QtQuick.Shapes` rasterization degrades at small sizes and fractional scale. `IconView.qml`/`IconTile.qml` now display `QPainter`-rasterized images from `IconImageProvider` at the requested physical pixel size. Measured against the same checkout before the change, offscreen sample mode, software backend (`--start-hidden --no-tray`, isolated temp socket):

| Check | Before | After | Delta |
| --- | ---: | ---: | ---: |
| Fresh hidden PSS (3 alternating pairs, median) | 39,999 kB | 40,408 kB | +409 kB (+0.40 MiB); under 40 MiB |
| Fresh hidden Private_Dirty (median) | 19,804 kB | 18,544 kB | −1,260 kB |
| Hidden PSS after 80 show/hide cycles | 44,504 kB | 45,121 kB | +617 kB (shared-page sensitive in this session; both runs include ambient processes) |
| Warm show/hide `frameSwapped` proxy (20 warmups + 60 measured, `opens=80`) | 0.135 ms med / 0.312 ms p95 | 0.131 ms med / 0.294 ms p95 | no regression |

Live Hyprland visual verification at `1.25×` (`grim` captures of the `tinyspot` layer at `393 209 750 475`, main palette and Settings) confirmed continuous rounded tile borders and smooth glyph edges; provider images are ready synchronously on the first frame. Full 100-cycle focus checklist was not re-run for this visual-only change.

### Dimensional result icons (2026-12-29)

Result rows now rasterize 26px illustrated icons (`image://tinyspot-icon/mini/<name>/26.00`)
through the existing `QPainter` provider instead of gradient tiles plus outline
glyphs. Measured against HEAD `b8bd10a` built separately in the same session,
offscreen sample mode, software backend (`--start-hidden --no-tray`, isolated
temp socket/config), 3 alternating before/after pairs with 80 show/hide cycles
each:

| Check | Before | After | Delta |
| --- | ---: | ---: | ---: |
| Fresh hidden PSS (median) | 41,656 kB | 41,759 kB | +103 kB (+0.10 MiB) |
| Fresh hidden Private_Dirty (median) | 20,560 kB | 19,024 kB | −1,536 kB |
| Hidden PSS after 80 show/hide cycles (median) | 51,076 kB | 51,560 kB | +484 kB (+0.48 MiB) |
| Hidden Private_Dirty after 80 cycles (median) | 28,640 kB | 27,356 kB | −1,284 kB |
| Warm show/hide `frameSwapped` proxy median (p95) | 192 µs (815 µs) | 179 µs (678 µs) | no regression (`opens=80`) |

Both fresh absolute PSS readings in this session sit slightly above the 40 MiB
target (shared-page sensitive; a separate long-running TinySpot daemon was
active during the run), but the icon change adds only ~0.1 MiB fresh and
~0.5 MiB after 80 cycles, with identical workload and backend. The provider
parses the static 26-unit path table once and relies on Qt's existing image
cache for repeated icon URLs; no background work was added. Full live
Hyprland checklist and compositor presentation timing were not re-run for this
visual change.

## Theme system check (2026-12-29)

The full semantic theme system adds `ui*` token resolution, per-theme preview colors and contrast correction, all computed only on theme/appearance/surface changes. Same-session A/B against the same tree before the change (3 alternating pairs, isolated offscreen live-mode daemon with minimal temp settings and onboarding complete, `QT_QUICK_BACKEND=software`, `--start-hidden --no-tray`, 20 warmups + 60 measured show/hide cycles via IPC, `opens=80`):

| Check | Before (median) | After (median) | Delta |
| --- | ---: | ---: | ---: |
| Fresh hidden PSS | 37,962 kB (37.1 MiB) | 38,114 kB (37.2 MiB) | +152 kB (+0.15 MiB); under 40 MiB |
| Fresh hidden Private_Dirty | 20,696 kB | 19,084 kB | −1,612 kB |
| Hidden PSS after 80 show/hide cycles | 41,259 kB | 41,445 kB | +186 kB (+0.18 MiB); both slightly over 40 MiB in this session (shared-page sensitive) |
| Hidden Private_Dirty after 80 cycles | 23,624 kB | 22,036 kB | −1,588 kB |
| Warm show/hide `frameSwapped` proxy | 118 µs med / 202 µs p95 | 115 µs med / 184 µs p95 | no regression; max ~3.5 ms, well under 30 ms |

Theme calculations (including per-theme previews for all discovered themes) run on theme changes and directory refreshes only; typing and scrolling add no theme work. Visual QA captured all 30 themes in both frosted and solid modes; see [TINYCAST-UI.md](TINYCAST-UI.md#theme-system-verification-notes-2026-12-29).

## Results template

Copy this table for each run and link the raw samples. Leave unknown measurements blank.

| Build and host | Workload | Metric | Attempts | Median | p95 | p99 | Failures | Evidence |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| | | | | | | | | |
