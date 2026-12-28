# File previews for dedicated file search

- **Date:** 2026-12-28
- **Status:** Implemented (V1); live full focus matrix and V1.1 formats pending
- **Related docs:** [Interaction design](../INTERACTION-DESIGN.md#file-and-clipboard-previews) · [Architecture](../ARCHITECTURE.md) · [Performance](../PERFORMANCE.md#file-preview-measurements-2026-12-28) · [Tinycast UI](../TINYCAST-UI.md)

## What landed

- `src/file_preview.{h,cpp}`: `FilePreviewService` plus an in-memory `QQuickImageProvider` (`image://filepreview/<token>`). One dedicated `QThreadPool` worker (max 1 thread), one latest-wins pending slot, 70 ms selection debounce, generation cancellation, and no background work while hidden. Preview metadata is published immediately before the worker runs.
- Formats and states (V1):
  - PNG, JPEG, WebP, GIF first-frame thumbnails, maximum `384×384`, aspect preserved; image decoding is bounded by 32 MiB encoded-size, 10,000 px side, 12M px source, and a 64 MB `QImageReader` allocation limit before any decode.
  - Plain-text/source/Markdown excerpts: read at most `16 KiB` from disk, normalize CRLF/controls, render at most 4096 chars / 120 lines, mark truncated excerpts, and treat NUL/binary text as unsupported.
  - Folders: icon + path metadata.
  - Unsupported files: icon, type/size/modified metadata, and a short explanation. Missing files report unavailable; symlinks/non-regular files are rejected.
- Caches and lifetime: 2 MiB decoded-image LRU, 64K-char text budget, 128 total entries; memory-only with no disk cache. Cleared on hide, dismiss, lock, disable, reset, Settings/leaving file mode, and reset-for-open. No filesystem watcher — selection change is the refresh point.
- `src/PreviewPane.qml` (lazy-loaded with `Loader`): stable `340px` right card with fixed metadata block and fixed content area; no spinner, no previous-image/text flash, metadata replaced immediately. Compact `750×475` outside dedicated file mode; expands to `1000×475` only in dedicated file search when previews are enabled and screen width is at least 1024 logical pixels. Narrow screens omit the pane.
- `src/Main.qml`, `src/main.cpp`: lazy `PreviewPane` loader, `Ctrl+Shift+P` shortcut, header **Preview** toggle pill, in-memory image provider registration, and layer-shell desired-size updates when the palette expands/returns. Lazy Settings toggle added under Search → File Search; sticky preference `filePreviewEnabled` persisted in `settings.json` (default true).
- `src/backend.{h,cpp}`: `preview` property, preview-enabled setting/toggle, pane-available plumbing, selection synchronization, hidden/lock clearing, and preview latency fields in `statsLine()` (`previews`, `preview_med_us`, `preview_p95_us`, `preview_max_us`, `preview_cache_*`, `preview_workers`).
- `tests/preview_tests.cpp` (`tinyspot_preview_tests`): settings persistence, immediate metadata/debounce, bounded/sanitized text, folder/unsupported/missing/GIF/PNG thumbnail checks, oversized encoded image rejection, 2 MiB cache bound + synchronous cache hit, single-worker latest-wins with delayed worker, hidden no-work/cache clear, and QML compact/expand/toggle/no-stale-content/unsupported/image-provider checks.

## Verification (2026-12-28)

- `./bin/test`: **7/7 suites pass**, zero compiler warnings (Release, `-Wall -Wextra -Wpedantic`).
- `qmllint --unqualified disable src/Main.qml src/SettingsView.qml src/PreviewPane.qml`: clean.
- Preview latency benchmark (offscreen software, 1920×1080 JPEG fixtures): image preview p50 78.2 ms / p95 **81.2 ms** / max 81.4 ms; cached preview p50/p95 **3 µs** / max 17 µs. See [Performance](../PERFORMANCE.md#file-preview-measurements-2026-12-28) for full conditions and regression comparisons.
- Live Hyprland isolated check: layer mapped at `750×475`; typing `f ` expanded to `1000×475` (`x 268 → 393` back), previews executed (`previews=2`, `preview_p95_us=81228`), second `Escape` returned to `750×475`, `hide` unmapped the layer, log clean.
- Hidden memory before/after (same-session alternating pairs): live hidden PSS 27,950 → 28,515 kB (+565 kB / +0.55 MiB; Private_Dirty +252 kB), offscreen sample hidden 28,064 → 28,643 kB (+579 kB / +0.57 MiB). Both well under 40 MiB; hidden CPU 0 ticks over 5 s.
- Local matching regression check (250 apps + 50,000 filenames, 720 queries): p95 2.09–2.66 ms before vs 2.23–2.25 ms after (< 5 ms target). Normal-search live typing proxy p95 8.5–11.0 ms (under 25 ms); file-mode typing p95 12.3–22.5 ms across 100-char bursts.

## Deliberately deferred

- **V1.1 PDF first-page and video thumbnails — thumbnail reuse investigation (no code added yet).** The freedesktop thumbnail spec stores shared previews under `$XDG_CACHE_HOME/thumbnails/normal` (128 px) and `large` (256 px) as PNGs keyed by file URI + mtime, and installed `.thumbnailer` files / `tumblerd` can generate them. Reusing an existing cache entry would avoid new decoders and stay local, but existing entries max out at 256 px (below our 384 px ceiling), may be absent/stale, and triggering an external thumbnailer adds process-spawn cost and a new privacy boundary. V1.1 should therefore start by reading existing cache entries only (validated against mtime/size, no spawning) behind the same `FilePreviewService` worker budget, then consider opt-in asynchronous thumbnailer generation only if measurement justifies it; otherwise keep icon + metadata. No external thumbnailer, PDF decoder, or video decoder ships in V1.
- Audio embedded artwork and Office metadata: later; unsupported files already keep icon and metadata.
- Filesystem watching: deliberately omitted; selection change updates previews and caches clear on dismissal.
- Full live `docs/HYPRLAND-CHECKLIST.md` matrix (100 focus cycles, fullscreen/mixed-scale/lock focus, compositor presentation feedback) remains to run on the desktop. Preview visual review with screenshot tooling remains optional.
