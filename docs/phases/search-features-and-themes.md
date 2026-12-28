# Search features, power commands, emoji, Google, and themes

- **Date:** 2026-12-28
- **Status:** Implemented (committed)
- **Related docs:** [Features](../FEATURES.md) · [Architecture](../ARCHITECTURE.md) · [ReUI design system](../REUI-DESIGN.md) · [T3 UI checklist](../T3-UI-CHECKLIST.md)

## What landed

### `68454ba` — calculator, file search, clipboard history, Omarchy commands, ranking, theme watching
- `src/calculator.{h,cpp}`: bounded recursive-descent arithmetic, percentages, constants, functions, base conversions, temperature/unit conversions, and strict thousands grouping; `=` forces evaluation and reports errors.
- `src/file_index.{h,cpp}`: compact in-memory UTF-8 filename arena (100,000 entries, depth 16, `NoSymLinks`, excluded hidden/generated/private dirs), async build on `QThreadPool` with generation cancellation; `f` prefix mode + opt-in global file results and Settings roots/prefix controls.
- `src/clipboard_history.{h,cpp}`: opt-in read-only parser for Omarchy's `$XDG_STATE_HOME/omarchy/clipboard-history.json` (4 MiB / 200 items), `cb` prefix mode, paste/open actions, and clearing on hide/dismiss/disable.
- `src/omarchy_controls.{h,cpp}` + `src/backend.cpp`: allowlisted curated Omarchy commands (Stay Awake, DND, bar/animations/screensaver, wallpaper cycle, lock, screenshots, OCR/QR capture, service restarts) with fixed static args and optional dismiss-before-run.
- `src/usage_store.{h,cpp}` + `src/backend.cpp`: adaptive local frecency ranking (opaque IDs, 256 items / 128 KiB, 14-day half-life, 2 s debounced save, resettable), skipping `clip:`/`calc:`/Google entries and omitting query text for bookmarks/clipboard.
- `src/theme.{h,cpp}`: live theme symlink watching for Omarchy theme switches and detection of installed themes.

### `f8687e6` — confirmed power commands
- Added **Shut Down**, **Restart**, and **Log Out** to the allowlist backed by `omarchy-system <action>`, requiring explicit confirmation via the action drawer.

### `8567192`, `3a8fbfe` — emoji picker
- `src/emoji_catalog.{h,cpp}`: bundled categorized emoji catalog (Smileys, Gestures, Nature, Food, Travel, Tech, Hearts, Symbols) with keyword search and stable opaque IDs.
- `em` prefix opens an 8-column labeled grid with category tabs, hover/selection preview bar, copy/label actions, and a dynamic **Frequently used** category driven by adaptive ranking.

### `2e95b56` — Google search
- `src/google_search.{h,cpp}`: opt-in `gg <query>` mode with direct search row and debounced, bounded, timeout-limited Google Suggest HTTPS requests. Suggestions are cancelled/cleared on query changes and hide/dismiss/disable; failures silently fall back to the direct row and can retry. Queries and suggestion IDs are never stored in `usage.json`.

### `fdedf9b`, `6a4ce40`, `2aba3e2`, `31c41f2`, `aa6d193` — ReUI/T3 themes and frosted glass
- Added built-in `reui` (ReUI Light), `reui-dark`, and `t3-dark` (T3 Code Dark) palettes plus installed Omarchy theme discovery.
- Unified every palette onto the T3 Code layout/geometry profile (palette-only themes), added shared frosted-glass alpha tokens (`applyGlassTokens`), borderless T3 search header/pills, and compositor-side Hyprland blur rule matching namespace `omarchy-launcher`.
- Settings Appearance exposes theme tiles, corner radius override/Auto (follows effective Hyprland/theme radius), compact rows, icons, section headers, and footer hints.

## Verification
- `./bin/test`: 5/5 suites pass (plus follow-up polish/regression tests).
- `qmllint --unqualified disable src/Main.qml src/SettingsView.qml`: clean.
- Follow-up fixes and measurements are recorded in [Bug-fix pass and tray icon](bug-fix-pass-and-tray.md).

## Remaining follow-ups
- Pins, network/Wi-Fi controls, theme cancel-rollback preview, shortcut editor/conflict detection, and full data deletion/export remain M2 work.
- Focus-ring styling on T3 borderless text inputs is intentionally not applied; T3 flat inputs rely on the caret.
