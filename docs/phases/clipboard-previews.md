# Clipboard previews for dedicated clipboard search

- **Date:** 2026-12-28
- **Status:** Implemented (verified; full live matrix pending)
- **Related docs:** [Interaction design](../INTERACTION-DESIGN.md#file-and-clipboard-previews) · [Architecture](../ARCHITECTURE.md) · [Performance](../PERFORMANCE.md#file-preview-measurements-2026-12-28) · [Tinycast UI](../TINYCAST-UI.md)

## What landed

- Extended `FilePreviewService` (`src/file_preview.{h,cpp}`) into the shared preview service for dedicated file and clipboard search with three selection kinds: file path, clipboard image path, clipboard text. It keeps one worker thread, one latest-wins pending slot, 70 ms debounce, generation cancellation, one shared 2 MiB decoded-image cache, one text cache budget, the same 384 px thumbnail/decoder limits, no disk cache, no watcher, and no background work while hidden.
- Clipboard images (`type: "image"`, absolute path in Omarchy history) are decoded through the same bounded image reader (`QImageReader` content detection, regular-file/symlink validation), show dimensions and size metadata, reuse the shared decoded-image LRU, and fall back to icon + explanation when missing/corrupt/oversized.
- Clipboard text is previewed from the already-in-memory history string with the same snippet sanitizer (≤ 4096 chars / 120 lines) and no disk read, temp file, or logging. Excerpt cache entries count against the shared text cache budget.
- Presentation context is applied per selection rather than baked into cached data, so a cached image path can be reused safely with `Clipboard image` type/source-line labels or normal file labels.
- `PreviewPane.qml` supports clipboard context: clipboard metadata labels (`Clipboard image`/`Clipboard text`), dimensions line, `Clipboard history · #N` source line, clipboard/image placeholder icons, and empty clipboard message. Clipboard-mode rows use an image glyph for image entries (filename/title unchanged) without decoding row thumbnails.
- `Main.qml` expands `750×475 → 1000×475` for dedicated enabled clipboard mode under the same rules as file search (previews enabled, screen ≥ `1024` logical px); normal search, global search, narrow displays, Settings, disabled sources, and preview-off stay compact with the off row. `Ctrl+Shift+P` and the header **Preview** pill toggle previews in both enabled dedicated modes.
- `Backend` syncs clipboard selection into the shared service, keeps disabled clipboard mode compact with its existing off row, and clears clipboard-derived preview state/cache whenever clipboard memory clears (leaving clipboard mode, hide/dismiss/lock/disable/reset/clear-view/actions). Settings copy is now **Show previews**; the persisted key remains `filePreviewEnabled` for compatibility.

## UI polish

- Dedicated search modes drop the redundant mode chip from the search header (back chevron + placeholder identify the screen), and dedicated-mode result rows omit the redundant trailing kind labels (`File`, `Clipboard`, `Bookmark`, `Search`; rows with an empty kind label are hidden so the layout reclaims that space).
- The preview card floats beside the results without a permanent divider rule. Its width is resizable `240–520px` via an invisible-at-rest vertical drag handle at the boundary that shows a subtle `2px` cue on hover/drag; result-list width reflows live and the card keeps its fill/rim/radius/spacing.

## Verification (2026-12-28)

- `./bin/test`: **7/7 suites pass**, zero compiler warnings. `tinyspot_preview_tests` cases cover clipboard image/text previews, missing clipboard image fallback, disabled-source compact off-row behavior, preview toggle, hidden/clear state, shared cache bounds, QML clipboard expansion/image/text/toggle, plus existing file-preview regressions.
- `qmllint --unqualified disable src/Main.qml src/SettingsView.qml src/PreviewPane.qml`: clean.
- Clipboard preview benchmark (offscreen software Release, 24 × 1920×1080 JPEG clipboard images, 8 in-memory texts, 100 cached alternations): image p50 78.2 ms / p95 **83.1 ms** / max 83.4 ms; text p50 71.8 ms / p95 72.9 ms; cached p50/p95 **4 µs** / max 11 µs. Shared cache ended at 1,990,656 image bytes (≤ 2 MiB), 14 entries, 34 worker runs.
- Live Hyprland isolated check (software backend, temp settings/state clipboard fixture): layer `750×475` compact → `1000×475` on `cb ` → `750×475` after `Ctrl+Shift+P` off → `1000×475` back on; stats reported `previews=1`, `preview_p95_us≈83.8 ms`; `hide` unmapped the layer; log clean.
- Hidden memory same-session alternating comparison against pre-clipboard-preview build: live median PSS 36,564 → 36,633 kB (under 40 MiB), Private_Dirty 20,566 → 19,824 kB; offscreen sample median PSS 37,964 → 37,183 kB, Private_Dirty 18,940 → 18,338 kB (no private-memory regression; no idle worker added).

## Deliberately deferred

- No row-level thumbnail decoding for clipboard lists (would decode many images and hurt responsiveness); the selected entry is the only decode.
- Filesystem watching remains omitted; selection change is the refresh point and clipboard previews clear with clipboard memory.
- Full live `docs/HYPRLAND-CHECKLIST.md` matrix (100 focus cycles, fullscreen/mixed-scale/lock focus, compositor presentation feedback) still remains to run on the desktop.
