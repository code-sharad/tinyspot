# Tinycast UI/UX Profile

**Source:** [tinycast.dev](https://tinycast.dev/) and the open-source [abue-ammar/tinycast](https://github.com/abue-ammar/tinycast) macOS launcher (AGPL-3.0). Its `docs/ui.md`, `docs/features/palette.md`, `Tinycast/DesignSystem/Theme.swift`, `Tinycast/Palette/RootPaletteView.swift` and the current README/source screenshots were used as the design reference; no Tinycast code is vendored here and the implementation is original QML built on Qt Quick.

This is the current launcher UI profile for every theme. Geometry, typography, spacing, motion and the floating-panel grammar are shared, while every theme resolves its own complete semantic palette (surfaces, borders, typography, accent, interaction and feedback colors). **TinySpot** is the default theme with explicit **Light** and **Dark** variants; **Follow Omarchy**, built-in presets and installed Omarchy themes each preserve their own palette identity. Every theme renders in **Frosted Glass** (theme-tinted translucent glass over Hyprland compositor blur) or **Solid** (opaque) mode.

## Design principles

1. **Surface = theme-tinted glass or solid.** Frosted Glass uses a translucent theme-colored surface over behind-window blur supplied by Hyprland's existing `tinyspot-blur` layer rule (no app-side blur, grain, noise, refraction or glowing borders). Solid mode uses the same palette fully opaque. Both modes keep the same geometry, typography and hierarchy.
2. **One semantic palette per theme.** Surfaces, borders, the text ladder, accent/on-accent, selection/hover and feedback colors come from the active theme's resolved tokens. Accent is used sparingly; contrast is validated against base and worst-case translucent surfaces rather than assumed.
3. **Clean viewport between fixed bars.** The search header stays at the top and a compact footer strip sits at the bottom; the result list scrolls in its own clipped viewport between them, so scrolled rows never paint over the search field or footer.
4. **Edges dissolve inside the viewport.** Row opacity fades near the list's own top and bottom edges without relying on overlap with header or footer chrome.
5. **Translucent layers compose coherently.** Launcher, Settings, cards and popovers use tuned opacity ladders so the theme tint and blur remain visible while text stays readable over bright, dark and busy wallpapers. Controls use subtle tonal fills, hover/selection overlays and a fine rim.
6. **Icons carry the color.** Result icons use rounded gradient tiles (or real XDG app icons); interface chrome uses monochrome 24×24 stroke paths. `IconView` and `IconTile` display images pre-rasterized with `QPainter` antialiasing by `IconImageProvider` at the exact device pixel size, so glyph edges, tile borders and rounded gradient corners stay smooth on the default software backend and at fractional display scales; the theme accent is retained only for semantic controls.
7. **macOS text scale, not iOS.** Tinycast's current SwiftUI source uses macOS text styles (`body` 13, `callout` 12, `subheadline` 11, `caption` 10, search 20, calculator values 22). Inter approximates SF Pro with tuned tracking (`-0.35` on 20px search text, `-0.25` on 22px calculator values); Inter Display's extra TTC face is not loaded (it added ~4 MiB PSS).

## Geometry

| Property | Value |
| --- | --- |
| Palette panel | `750 × 475` compact; expands to `1000 × 475` only in dedicated file or clipboard search when previews are enabled and the screen is at least `1024` logical pixels wide; default `26px` radius drawn as a superellipse-like continuous corner (`SmoothPanel`, 13 sample points per corner) on the main palette; Settings uses a rounded `26px` surface. Explicit radius overrides `0/4/8/12/16` still work |
| File & clipboard preview pane | Lazy-loaded right column (default `340px` wide, results left `660px`, resizable `240–520px` by dragging its vertical boundary) inside dedicated file or clipboard search; the drag handle is invisible at rest and shows a subtle `2px` cue on hover/drag, with no permanent vertical divider rule. Inset `12px` floating card using `uiCardFill`/`uiCardStroke`, fixed metadata header (two-line title, type · dimensions/size, modified optionally, monospace path/source line), and a stable content area below for the thumbnail or plain-text excerpt. Clipboard entries use `Clipboard image`/`Clipboard text` labels and `Clipboard history · #N` source lines. Placeholder uses a `88px` rounded control tile with a `38px` stroke icon (`image`/`clipboard`/`folder`/`warning`); no spinner |
| Header | `36px` row, `10px` top padding, `16px` outer gutter, `22px` icon slot, `12px` icon-to-field gap; no mode chip in dedicated modes (back chevron and placeholder identify the screen); the right accessory is the `Preview` toggle pill (`28px` high, `8px` radius) in file or clipboard mode or the emoji category pill (`28px` high, `8px` radius) in emoji mode; Settings/options live in the footer strip instead |
| Search icon | `18px` medium, secondary ink |
| Search field | `20px` regular, `-0.35` tracking, white/black primary ink, tertiary `40%`/`42%` placeholder |
| List viewport | Clipped below the `46px` header and above the footer strip (`+4px` gap); list header/footer padding `4px`/`8px`; scrolled rows cannot overlap the search field or footer; the `4px` overlay scrollbar thumb sits `4px` from the right edge with a `6px` gutter before the row pills |
| Section header | `11px` medium, `14px` line height, secondary ink, `4px` under; `12px` above every header except the first |
| Result row | `38px` high in a `42px` slot (`4px` vertical gap between pills), `10px` radius, `8px` left inset and `14px` right inset (leaving the `6px` scrollbar gutter), `10px` icon-to-title gap; dedicated-mode rows omit redundant trailing kind labels (`File`, `Clipboard`, `Bookmark`, `Search`) to give entry details more room; mixed global results keep kind labels |
| Result icon | `26px` tile (26% corner ratio), real app icon or gradient tile with a `24×24` stroke icon at ~58% size |
| Row title / secondary | `13px` regular primary / `12px` regular secondary (subtitle, kind label, trailing context) |
| Calculator lead card | `108px` high, `10px` radius, `22px` values with `-0.25` tracking, `15px` arrow, `10px` badge text in `17px` pills |
| Emoji grid | `16px` left / `8px` right inset, `8px` gaps, 8 square cells, `16px` header inset, `12px` cell radius, white 2px selection ring + 1px inner ink border |
| Footer strip | `40px` full-width band at the bottom with subtle tint (`7%` white dark / `4.5%` black light), `uiFooterFill` subtle theme-ink tint, `1px` top separator and bottom corners following the panel's `26px` superellipse silhouette via the shared `smoothBottomPath` geometry; right-aligned `28px` `Options` button (`8px` radius, sliders icon, `12px` medium label, `8px` right inset); immediately left of it (`8px` gap) a `28px` `Settings` shortcut hint with a single filled `Ctrl + ,` keycap and label, styled after T3's footer hints and clickable as well as bound to `Ctrl+,`; in emoji mode the hovered or selected emoji label is left-aligned at the `16px` inset (`12px` medium secondary ink, elided before the Settings shortcut); toggled from Settings → Appearance (`Show footer strip`, default on) |
| Keycap chip | `18px` high, `6px` radius, `10px` regular outline border; the filled footer variant uses `11px` medium primary ink on `uiControlSurface` |
| Unified Options panel | `356px` wide, `16px` radius, right-aligned (`8px` inset, same edge as the footer Options button) and `8px` above the footer strip, height capped at `392px` (or available height); `38px` search row at top; `26px` section headers; `42px` actionable rows at `10px` radius with `20px` icon slot, `13px` title / `11px` detail and shortcut chips; `18px` top and bottom scroll fades with matching header/footer padding so scrolled rows melt out instead of showing a cut-off icon |
| Emoji category popover | `220px` wide, `16px` radius, `38px` top search row, `36px` category rows at `10px` radius, `8px` inset |
| Settings | `232px` sidebar, `52px` toolbar, `10px` grouped cards, `13px` titles, `12px` secondary text, `11px` section labels, `32 × 18` switches |

## Color tokens (`Theme` `ui*` properties)

All rendered QML uses the app-facing `ui*` tokens resolved in C++ (`src/theme.cpp`) for the active theme, TinySpot appearance mode (`dark`/`light`/`system`; single-appearance themes keep their native appearance) and the global surface mode (`frosted`/`solid`). Tokens update only when theme, appearance or surface mode changes — never during typing or scrolling.

| Group | Tokens |
| --- | --- |
| Launcher & chrome | `uiPanelFill`, `uiPanelStroke`, `uiFooterFill` |
| Settings & cards | `uiSettingsBackground`, `uiSettingsSidebar`, `uiSettingsCard`, `uiSettingsCardBorder`, `uiCardFill`, `uiCardStroke` |
| Popovers & controls | `uiPopoverBackground`, `uiPopoverBorder`, `uiControlSurface`, `uiControlHover`, `uiControlPressed`, `uiControlBorder` |
| Rows & selection | `uiRowHover`, `uiRowSelected`, `uiRowSelectedHover`, `uiSidebarSelection`, `uiMenuHover`, `uiSeparator`, `uiMenuSymbol` |
| Typography | `uiTextPrimary`, `uiTextSecondary`, `uiTextTertiary` |
| Accent & feedback | `uiAccent`, `uiOnAccent`, `uiAccentSoft`, `uiWarning`, `uiWarningSoft`, `uiWarningBorder`, `uiDanger`, `uiDangerSoft`, `uiSuccess`, `uiSuccessSoft`, `uiSuccessBorder` |
| Emoji & placeholders | `uiEmojiCell`, `uiEmojiHoverBorder`, `uiEmojiSelectionBorder`, `uiEmojiInnerBorder`, `uiIconPlaceholder` |

### Surface modes

- **Frosted Glass (default):** theme-tinted RGBA surfaces over existing Hyprland compositor blur. Launcher panel opacity stays in the 65–80% range (TinySpot 78% dark / 80% light), Settings background 85–95% (88%), layered Settings sidebar/cards ≤95% effective, and popover tokens 90% over the launcher (92–98% effective). Each theme mixes a small accent tint into its own background; bundled themes carry a tuning entry for distinct glass tint and opacities while newly installed themes derive theirs automatically. Text is validated against worst-case composites over pure white and pure black wallpaper extremes as well as the base palette.
- **Solid:** panel, Settings, card and popover fills are fully opaque (alpha 255) while retaining the same theme palette, borders and hierarchy without backdrop blur. The preference is global, persisted in `settings.json` as `surfaceMode` (`frosted`/`solid`) and independent of theme selection.

### Default TinySpot palettes (seed colors before contrast adjustment)

| Role | TinySpot Dark | TinySpot Light |
| --- | --- | --- |
| Canvas | `#17181b` | `#f5f5f7` |
| Surface / Elevated | `#202126` / `#282a30` | `#ffffff` / `#ffffff` |
| Foreground | `#f5f5f7` | `#1d1d1f` |
| Accent | `#0a84ff` (nudged for contrast on elevated surfaces) | `#0068d9` |
| Border | `#3a3c44` | `#d6d6dc` |
| Warning / Danger | `#ffb900` / `#ff6467` | `#9a5b0b` / `#c4001a` |

`themeId: "tinyspot"` is the fresh-install default; `appearanceMode` selects `dark` (default), `light`, or `system` (follows the Omarchy `colors.toml` light/dark mode). Existing saved `themeId` values (`system`, `dark`, `light`, `reui`, `reui-dark`, `t3-dark`, `omarchy:<slug>`) remain valid and keep their old preferences. Imported Omarchy themes keep their native appearance.

### Theme sources and contrast correction

- **Follow Omarchy (`system`)** parses live `colors.toml`; **Graphite Dark**, **Paper Light**, **ReUI Light/Dark** and **T3 Code Dark** use curated seeds; **installed Omarchy themes** derive from their `colors.toml`. All resolve surfaces, text ladder, accent and feedback colors through the same central engine, so newly installed themes work automatically.
- Contrast validation runs when a palette is resolved: primary text ≥7:1 preferred on base surfaces, secondary/meaningful muted text ≥4.5:1, accent text/icons ≥4.5:1 on base surfaces, `uiOnAccent` ≥4.5:1 on `uiAccent`, warning/danger ≥4.5:1. Frosted composites over white/black wallpaper extremes additionally keep primary ≥4.5:1, secondary ≥4.0:1, tertiary ≥3.5:1, warning/danger ≥3.5:1 and accent icons/focus ≥3.0:1. Problematic raw theme colors are minimally adjusted instead of replaced wholesale.
- **Appearance previews:** theme tiles render miniature launcher previews from the same resolved tokens (canvas, surface, primary/muted text, accent, selection, border), grouped into Default Themes, Built-in Themes and searchable Omarchy Themes. Selecting a tile applies instantly; **Apply to desktop** remains a separate action for Omarchy themes; **Reset appearance** resets only theme/appearance/surface/radius/display options.
- Legacy palette tokens and the older `tiny*` monochrome tokens remain exposed for compatibility and diagnostics; the palette QML reads only the `ui*` tokens above.

## Interaction and screen mapping

| Tinycast | TinySpot |
| --- | --- |
| `⌥Space` launcher, `esc` clears search, goes back one screen, then closes | `Alt+Space` toggle; `Escape` clears the options/menu query, then closes it; on a mode screen it clears the sub-query, then exits the mode; in Settings it clears a nonempty sidebar/theme search query first, then leaves Settings; on the main screen it clears the query, then dismisses and restores focus |
| `⌘K` Actions popover with search | `Ctrl+K` toggles the separate Actions popover anchored bottom-right (`320px`) above the footer strip: selected item actions with icons, shortcut chips, its own search field and `Alt+<key>` shortcuts |
| Footer options menu | The footer strip's right-aligned `Options` pill opens the Options panel anchored to the same right edge: **Settings** (full management, refresh/reset, shortcuts and modes live in the Settings window) plus **Search** modes (Search files, Emoji & symbols, Clipboard history, Search bookmarks, Search Google with prefix keys); selected-item actions are not duplicated here and stay in the `Ctrl+K` Actions popover. The adjacent `Ctrl+,` `Settings` hint opens or closes the same Settings view by click or keyboard |
| Row activation | `Enter` or a row tap activates the selected result; the old footer Launch/Open Application button and bottom `Actions Ctrl K` pill are removed |
| File & clipboard preview pane | Dedicated file or clipboard search expands once to show results left and a stable preview card right; normal/search-with-files/disabled/narrow layouts stay compact. Metadata replaces immediately on selection, then the bounded thumbnail or text excerpt loads after a short settle. `Ctrl+Shift+P` or the header `Preview` pill toggles it and persists the setting |
| Emoji category dropdown in header | Header accessory shows the current category (`grid`/chevron icons) and opens a `220px` searchable category popover; the grid uses Tinycast's square tiles, selection ring and `11px` section header |
| Calculator lead card | First-row calculator entry renders as a `108px` two-column lead card with expression/result, arrow and `Kilometers`/`Miles`-style unit pills; `Calculator` section header is shown above it |
| Inline section headers and counts | Group labels are sentence-cased (`Application`, `System Action`, `System Setting`, `Search`) and split `Label · count` into title + tertiary count; filtered queries show a synthetic `Results` section |
| Mode search screens | Typing a mode prefix or choosing its row in Options enters a focused search screen: the prefix (`em `, `f `, `b `, `g `, clipboard) stays hidden behind the mode placeholder and header becomes a back chevron; empty Backspace clears the sub-query and then exits the mode; `Escape` clears the sub-query before exiting the mode |
| Settings grouped Form window | `Ctrl+,` or Options → Settings opens the lazy-loaded Settings window: `232px` sidebar with search and sectional navigation (`Bookmarks`, `Search`, `Appearance`, `General`, `Shortcuts`), toolbar history/title, grouped cards, native-style switches and chips. Appearance has **Surface** (Frosted Glass / Solid), **Theme variant** (Light / Dark / System for TinySpot; disabled for single-appearance themes), miniature-preview theme tiles in Default / Built-in / searchable Omarchy groups, **Corner Radius**, **Display** (compact rows, icons, section headers, footer strip) and **Reset appearance**. General includes **Welcome Guide → Show Again** |
| Welcome Guide | Three-step onboarding modal (`680×480`, 26px rounded surface): deep charcoal vertical gradient with subtle indigo top glow, hairline translucent border, `64px` footer separated by a hairline with `< Back` pill (hidden on step 1), centered expanding progress pill/dots and a right-aligned indigo **Next/Skip/Continue/Get Started** pill with inline `↵` badge. Step 1 has logo glow entrance and a 2×4 feature tile grid (hover lift/rim, staggered reveal); step 2 is a grouped card of five square switches; step 3 has extruded dark keycaps with accent highlight, launcher preview card, and launch-at-login row. All motion is disabled under reduced motion; the surface is dark in both theme appearances |

List scrollbars stay hidden at rest and appear at `42%` ink opacity while scrolling (the thin thumb remains in the tree for tests). The results and emoji scroll thumbs are `4px` wide and sit `4px` from the right edge; result pills stop `6px` before the thumb so adjacent hover/selection pills and the scrollbar never touch. The result list scrolls inside its clipped viewport between the header and footer strip, so rows fade cleanly instead of mixing with the search field. Overlay controls (header accessories and back chevron, footer strip Settings shortcut and Options button, popover rows and the click-away layer) use `TapHandler.WithinBounds` so they grab exclusively on press and cannot also activate a result row from the same click. Focusing a window result or restoring the previous window on cancel preserves the pointer position (the Hyprland focus dispatch is paired with an atomic cursor restore while `follow_mouse` is temporarily disabled), and hiding the palette clears transient in-window menus, HUD and scroll state before the next open. Turning off `Show footer strip` removes the bottom strip and extends the clipped list to the bottom; `Ctrl+K` and `Ctrl+,` remain available from the keyboard and are listed in Settings → Shortcuts. The palette keeps the existing input/focus safety invariants: query-generation cancellation, stable selected identity, focus restoration, `Ctrl+K`/`Ctrl+,`/`Esc` handling and `SUPER + SPACE` independence.

## Visual verification

Reproduce offscreen captures with the existing look hooks:

```bash
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
  OMARCHY_LOOK_THEME=tinyspot OMARCHY_LOOK_APPEARANCE=dark OMARCHY_LOOK_SURFACE=frosted \
  OMARCHY_LOOK_SCREENSHOT=/tmp/tiny-demo.png ./build/tinyspot --sample serve

# Unified Options panel, hidden footer strip, emoji menu, calculator, empty state, settings
OMARCHY_LOOK_OPTIONS=1
OMARCHY_LOOK_HIDE_FOOTER=1
OMARCHY_LOOK_QUERY='em ' OMARCHY_LOOK_EMOJI_MENU=1
OMARCHY_LOOK_QUERY='500 km to mi'
OMARCHY_LOOK_QUERY='zzzzzz'   # empty state
OMARCHY_LOOK_SETTINGS=1 OMARCHY_LOOK_TAB=1
# Solid surface + light TinySpot variant
OMARCHY_LOOK_SURFACE=solid OMARCHY_LOOK_APPEARANCE=light OMARCHY_LOOK_SETTINGS=1 OMARCHY_LOOK_TAB=1
```

See `docs/HYPRLAND-CHECKLIST.md` for live focus, input and compositor verification; the new surface is `750 × 475` on layer-shell and uses the `tinyspot` namespace for Hyprland blur.

## Verification notes (2026-12-28)

- `./bin/test`: 7/7 suites pass, no compiler warnings; `qmllint --unqualified disable src/Main.qml src/SettingsView.qml src/PreviewPane.qml` clean. Regression checks cover: result list clipped between header and footer strip, `4px` row-pill gap and `6px` right-hand scrollbar gutter, `4px` scrollbar thumb geometry on results and emoji grid, footer `Ctrl+,` Settings shortcut hint labels/click/focus return without activating a row, footer `Show footer strip` default/toggle and list reflow, Options panel right alignment/search/focus/reset and simplified contents (Settings + Search modes only), separate `Ctrl+K` Actions popover, tapping the footer Options control over the list without activating a result, hiding the palette clearing transient popovers, and preview layout/cache/toggle behavior.
- Offscreen sample hidden PSS (same workload before/after this change): fresh **26,003 → 25,968 kB**; after 80 show/hide cycles **30,979 → 30,966 kB** (no regression; still under the 40 MiB target). Warm show/hide `frameSwapped` proxy (`opens=80`, 20 warmups + 60 measured): median **0.102 → 0.106 ms**, p95 **0.169 → 0.191 ms**, max **9.10 → 13.93 ms** (noise-level, far below the 30 ms warm-open target).
- Footer corner geometry: the footer tint previously used a circular `Rectangle` radius over the panel's inset superellipse path, leaving a dark crescent of un-tinted scrim inside the rim at both bottom corners. It now uses `Icons.smoothBottomPath` with the same superellipse sampling as `SmoothPanel`, and `tinyspot_tests` verifies corner and center footer pixels match at `750×475`. Same-tree A/B offscreen sample (80 show/hide cycles) showed no regression: fresh Private_Dirty median **20,636 → 20,630 kB**, after cycles **28,300 → 28,304 kB**; warm open `frameSwapped` proxy median **149.5 → 148.5 µs**, p95 **761 → 622 µs**.
- Isolated live Wayland sample check (software backend, temp socket, `--start-hidden --no-tray`): layer `tinyspot` mapped at **750 × 475**, typing `atl` updated query length to 3, first Escape cleared the query, second Escape hid the panel and unmapped the layer.
- Icon rendering (software backend): the software scene graph paints rounded gradient `Rectangle` tiles with aliased/stepped corners and borders, and `QtQuick.Shapes` path edges vary with scaling. `IconView.qml` and `IconTile.qml` now source `image://tinyspot-icon/...` from `IconImageProvider`, which rasterizes paths and complete tiles via `QPainter` with antialiasing at the requested physical pixel size. Verified at offscreen 1× and 1.25×, and on the live Hyprland session at `1.25×` (main palette + Settings sidebar): rounded tile borders are continuous and glyph edges are smooth. `tinyspot_tests` adds a 33px (26px at 1.25×) tile/icon regression check asserting antialiased partial-alpha edges, rounded transparent corners, the 20% white rim, and synchronous `Image.Ready` in QML. Fresh offscreen sample hidden PSS median **39,999 → 40,408 kB** (+409 kB, under the 40 MiB target), Private_Dirty **19,804 → 18,544 kB**; warm show/hide `frameSwapped` proxy median **0.135 → 0.131 ms**, p95 **0.312 → 0.294 ms** (`opens=80`). See [Performance](PERFORMANCE.md#icon-antialiasing-check-2026-12-28) for details.
- Prior Tinycast pass notes (still applicable to the unchanged surfaces): live hidden PSS **40,750 kB** (~39.8 MiB) isolated single instance, versus pre-Tinycast `master` **38,090 kB**; full interactive `docs/HYPRLAND-CHECKLIST.md` matrix (100 live cycles, fullscreen/mixed-scale/lock focus checks) and compositor presentation timing remain unverified in this pass.

## File and clipboard preview verification notes (2026-12-28)

- Dedicated file and clipboard search each expand the layer surface from `750×475` to `1000×475` and back to `750×475`, keeping the search header and footer fixed. The preview card is lazy-loaded and hidden in normal search, global file results, narrow screens, Settings, and preview-off mode.
- Offscreen/live preview checks: metadata appears immediately, previous content is hidden before the next item arrives, cached images are returned synchronously, clipboard image thumbnails and clipboard text excerpts render in the same card, disabled clipboard mode stays compact with its off row, and unsupported/missing/folder/image/text states render without layout shifts. See [Performance](PERFORMANCE.md#file-preview-measurements-2026-12-28) for latency and memory results.

## Theme system verification notes (2026-12-29)

- `./bin/test`: 8/8 suites pass, zero compiler warnings; `qmllint --unqualified disable src/Main.qml src/SettingsView.qml src/PreviewPane.qml` clean. New coverage: `themeEngineContrastSurfaceModesAndDefaults` validates the full semantic token contract, frosted opacity ranges, solid opacity, contrast targets on base and worst-case white/black wallpaper composites, TinySpot Light/Dark, native imported appearance, and surface preference independence across deterministic fixtures plus every installed Omarchy theme under `/usr/share/omarchy/themes` (both surface modes). `qmlThemePickerPreviewsSurfaceAppearanceAndReset` clicks theme tiles, verifies preview data and pixel repaint, Surface chips, Light/Dark/System chips, imported-theme disabled state, live Omarchy search + Escape clearing, keyboard activation, and independent Reset appearance. `appearanceSettingsResetIndependently` and settings-store tests cover defaults, invalid-mode normalization, persistence and preserving non-appearance settings.
- Visual QA: all 30 available themes (TinySpot, 5 built-in presets, 24 installed Omarchy themes) were captured in both **Frosted Glass** and **Solid** modes offscreen (`OMARCHY_LOOK_SURFACE`, `OMARCHY_LOOK_APPEARANCE`) — 60 captures reviewed for palette identity and readability — plus Settings Appearance captures for dark/light TinySpot and solid Catppuccin. Theme tiles use the same resolved tokens as the launcher; bundled themes carry per-theme tint tuning while all palettes pass the contrast validator.
- Isolated live Hyprland check (software backend, temp config/settings/socket, `--no-tray`, previous focus a `foot` terminal): layer `tinyspot` mapped at `750 × 475` at `393,209`; frosted main palette over the live wallpaper stayed legible with blur; typing `atl` populated results (`keys=2` recorded); first Escape cleared the query, second dismissed and restored focus to `foot`. `Ctrl+,` opened Settings; typing `app` filtered the sidebar, first Escape cleared the query with Settings still open, second returned to the launcher, third dismissed and restored `foot`. Daemon log contained only the `ready:` line. Full 100-cycle matrix, fullscreen/mixed-scale/lock cases and compositor presentation timing were not re-run for this change.
- Memory/latency (same-session A/B, 3 alternating pairs; isolated offscreen live-mode daemon, software backend, minimal temp settings with onboarding complete, 20 warmups + 60 measured show/hide cycles, `opens=80`): fresh hidden PSS median **37,962 → 38,114 kB** (+152 kB, ~37.1→37.2 MiB; under 40 MiB); after 80 cycles median **41,259 → 41,445 kB** (+186 kB; both baseline and new build sit slightly over the 40 MiB target in this session due to shared-page accounting); fresh Private_Dirty median **20,696 → 19,084 kB** (lower), after cycles **23,624 → 22,036 kB**. Warm `frameSwapped` proxy median **118 → 115 µs**, p95 **202 → 184 µs**, max ~3.4→3.5 ms (well under 30 ms; no regression). Theme tokens and previews are computed only on theme/appearance/surface changes; no work was added to typing or scrolling.
