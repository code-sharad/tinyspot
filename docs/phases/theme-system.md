# Theme system: full semantic palettes, TinySpot defaults, frosted/solid surfaces

- **Date:** 2026-12-29
- **Status:** Implemented (uncommitted worktree verification)
- **Related docs:** [Tinycast UI](../TINYCAST-UI.md) · [Interaction design](../INTERACTION-DESIGN.md) · [Features](../FEATURES.md) · [Architecture](../ARCHITECTURE.md) · [Performance](../PERFORMANCE.md)

## What landed

- **Default TinySpot theme:** `themeId: "tinyspot"` is the fresh-install default with explicit `appearanceMode` (`dark` default, `light`, `system`). TinySpot Dark and TinySpot Light use the ReUI Dark and ReUI Light palettes; legacy saved `reui` / `reui-dark` ids migrate to TinySpot Light/Dark and their separate picker entries were removed. Other saved ids (`system`, `dark`, `light`, `t3-dark`, `omarchy:<slug>`) remain valid.
- **Full semantic tokens:** `Theme` resolves app-facing `ui*` tokens (panel/settings/card/popover surfaces, borders, text ladder, accent/on-accent, row/hover/selection, warning/danger/success, emoji/placeholders) for every theme. QML consumes these tokens; legacy palette and `tiny*` tokens remain for compatibility/diagnostics.
- **Palette curation and contrast:** Follow Omarchy, built-in presets and installed Omarchy themes derive complete palettes; contrast validation minimally adjusts text/accent/feedback colors against base surfaces and worst-case frosted composites over white/black wallpapers. Bundled themes have glass tint/opacity tuning; newly installed themes derive automatically. Theme preview maps use the same resolved tokens.
- **Frosted Glass / Solid surface modes:** Global persisted `surfaceMode` (`frosted` default / `solid`). Frosted uses theme-tinted translucent surfaces over existing Hyprland compositor blur with tuned opacity ranges (launcher 65–80%, Settings 85–95%, popovers 92–98% effective); Solid uses opaque fills. No app-side blur, grain or noise.
- **Appearance UI:** Surface chips, TinySpot Light/Dark/System variant chips (disabled for native single-appearance themes), miniature-preview theme tiles grouped into Default / Built-in / searchable Omarchy Themes, separate Apply to desktop link, and independent Reset appearance.
- **Input and settings plumbing:** `appearanceMode` and `surfaceMode` persisted in `settings.json`; backend getters/setters/signals and `resetAppearance()`; Escape clears Settings sidebar/theme search queries before closing Settings; look hooks `OMARCHY_LOOK_SURFACE` / `OMARCHY_LOOK_APPEARANCE`.

## Verification

- `./bin/test`: 8/8 suites pass, zero compiler warnings.
- `qmllint --unqualified disable src/Main.qml src/SettingsView.qml src/PreviewPane.qml`: clean.
- Contrast contract tests cover built-in presets, fixtures and all 24 installed Omarchy themes in frosted/solid modes.
- Visual QA: 56 captures (28 themes × 2 surface modes, with TinySpot using ReUI Dark/Light) plus Settings captures; live Hyprland subset verified layer mapping, typing, Escape query clearing/dismissal, focus restoration and Settings Escape order.
- Same-session A/B: fresh hidden PSS 37.1→37.2 MiB (+0.15 MiB), 80-cycle PSS 41,259→41,445 kB (+0.18 MiB, both slightly over 40 MiB in this session); warm `frameSwapped` proxy 118→115 µs median; no typing-path work added.
- Full 100-cycle focus/fullscreen/mixed-scale/lock matrix and compositor presentation timing remain unverified for this change.
