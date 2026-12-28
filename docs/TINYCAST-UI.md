# Tinycast UI/UX Profile

**Source:** [tinycast.dev](https://tinycast.dev/) and the open-source [abue-ammar/tinycast](https://github.com/abue-ammar/tinycast) macOS launcher (AGPL-3.0). Its `docs/ui.md`, `docs/features/palette.md`, `Tinycast/DesignSystem/Theme.swift` and `Tinycast/Palette/RootPaletteView.swift` were used as the design reference; no Tinycast code is vendored here and the implementation is original QML built on Qt Quick.

This is the current launcher UI profile for every theme. `themeId` still selects a base palette family and light/dark appearance, but geometry, typography, the monochrome alpha ramp and the floating-panel grammar are shared.

## Design principles

1. **Surface = scrim over behind-window blur.** One translucent scrim, no solid canvas or hard chrome. Hyprland's `omarchy-launcher-blur` layer rule provides the blur behind the `layer-shell-qt` surface.
2. **One monochrome alpha ramp.** Ink is white on dark or black on light at fixed stops; there are no opaque grays on the surface.
3. **Floating bars, not chrome.** The search header and footer are transparent overlays; the list fills the panel and passes beneath them.
4. **Edges dissolve, they do not clip.** Rows fade as they pass under the header/footer instead of ending at hard bar boundaries.
5. **Glass only on floating controls.** The footer menu circle, action capsule and in-window popovers use a translucent fill and bright rim; the main palette surface stays a flat scrim.
6. **Icons carry the color.** Result icons use rounded gradient tiles; the interface itself stays monochrome except for semantic status and system accent controls.

## Geometry

| Property | Value |
| --- | --- |
| Palette panel | `750 × 475`, default `26px` radius (`Auto` is fixed at 26; explicit radius overrides `0/4/8/12/16` still work) |
| Header | `36px` row, `10px` top padding, `16px` outer gutter, `22px` icon slot, `12px` icon-to-field gap |
| Search icon | `18px` medium, secondary ink |
| Search field | `20px` regular, white/black primary ink, tertiary `40%`/`42%` placeholder |
| List inset | `8px` horizontal, `4px` top padding, `8px` bottom padding; header/footer overlay |
| Section header | `15px` medium, secondary ink; `4px` under; `12px` above every header except the first |
| Result row | `38px` high, `10px` radius, `8px` horizontal content inset, `10px` icon-to-title gap |
| Result icon | `26px` tile (26% corner ratio), 60% white glyph, top-to-bottom gradient |
| Row title / trailing | `17px` regular primary / `16px` regular secondary |
| Calculator card | `136px` high, `10px` radius, `26px` values, `12px` badge pills |
| Emoji grid | `16px` outer inset, `8px` gaps, 8 square cells, `12px` cell radius, white 2px selection ring + 1px inner ink border |
| Footer | `52px` overlay; `36px` menu circle at `8px` inset; `36px` action capsule with `28px` inner buttons and `4px` padding |
| Keycap chip | `18px` high, `6px` radius, `12px` medium, outline border or `10%` control surface |
| Popover menu | `16px` radius, `8px` margin, `36px` rows at `10px` radius, `20px` glyph slot, `8px` row icon gap, capped at 5.5 rows; `320px` actions, `276px` app menu, `220px` emoji categories |
| Settings | `232px` sidebar, `52px` toolbar, `10px` grouped cards, `13px` titles, `12px` secondary text, `32 × 18` switches |

## Color tokens (`Theme` tiny* properties)

Dark values are Tinycast's frozen literals; light values invert the ink.

| Token | Dark | Light |
| --- | --- | --- |
| `tinyScrim` | black 40% | white 55% |
| `tinyTextPrimary` | white 100% | black 100% |
| `tinyTextSecondary` | white 60% | black 60% |
| `tinyTextTertiary` | white 40% | black 42% |
| `tinySelection` | white 10% | black 9% |
| `tinyHover` | white 5% | black 4.5% |
| `tinyMenuHover` | white 10% | black 9% |
| `tinySeparator` | white 10% | black 12% |
| `tinyControlSurface` | white 10% | black 8% |
| `tinyControlHover` / `tinyControlPressed` | white 16% / 24% | black 14% / 20% |
| `tinyControlBorder` | white 20% | black 18% |
| `tinyCardFill` / `tinyCardStroke` | white 5% / 10% | black 4% / 10% |
| `tinyEmojiCell` | white 4.5% | black 4% |
| `tinyEmojiHoverBorder` / `tinyEmojiSelectionBorder` | white 42% / 92% | black 34% / 72% |
| `tinyAccent` | `#0a84ff` | `#007aff` |
| `tinySettingsBackground` / `tinySettingsSidebar` | `#1e1e1e` / `#252525` | `#f2f2f4` / `#e9e9eb` |
| `tinySettingsCard` | `#262626` | `#ffffff` |

Legacy ReUI/T3 palette tokens remain for compatibility and diagnostics; the palette QML reads the `tiny*` tokens.

## Interaction and screen mapping

| Tinycast | Omarchy Launcher |
| --- | --- |
| `⌥Space` launcher, `esc` clears search, goes back one screen, then closes | `Alt+Space` toggle; `Escape` clears the actions/menu query, clears the main query, then dismisses and restores focus |
| `⌘K` Actions popover with bottom search field | `Ctrl+K` glass popover anchored bottom-right, header = selected item, per-action shortcut chips, `Alt+<key>` shortcuts, and its own bottom `Search for actions…` field |
| Footer menu circle with app menu | Footer menu circle opens the app menu popover (Settings, Refresh index, Reset ranking) |
| Floating primary-action + Actions capsule | Footer capsule shows the selected item's verb + noun (`Focus Worktree`, `Open File`, `Toggle Night Light`) and `Actions Ctrl K` |
| Emoji category dropdown in header | Header accessory shows the current category and opens a searchable category popover; the grid uses Tinycast's square tiles, selection ring and section header |
| Calculator lead card | First-row calculator entry renders as a two-column lead card with expression/result and badge pills; `Calculator` section header is shown above it |
| Inline section headers and counts | Group labels are sentence-cased and split `Label · count` into title + tertiary count; filtered queries show a synthetic `Results` section |
| Settings grouped Form window | Settings uses a 232px sidebar with search, sectional navigation, toolbar history/title, grouped cards, native-style switches and chips |

List scrollbars stay hidden at rest and appear at `30–42%` ink opacity while scrolling (the thin thumb remains in the tree for tests). The palette keeps the existing input/focus safety invariants: query-generation cancellation, stable selected identity, focus restoration, `Ctrl+K`/`Ctrl+,`/`Esc` handling and `SUPER + SPACE` independence.

## Visual verification

Reproduce offscreen captures with the existing look hooks:

```bash
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
  OMARCHY_LOOK_THEME=t3-dark OMARCHY_LOOK_SCREENSHOT=/tmp/tiny-demo.png \
  ./build/omarchy-launcher --sample serve

# Actions popover, app menu, emoji menu, calculator, empty state, settings
OMARCHY_LOOK_ACTIONS=1
OMARCHY_LOOK_APP_MENU=1
OMARCHY_LOOK_QUERY='em ' OMARCHY_LOOK_EMOJI_MENU=1
OMARCHY_LOOK_QUERY='= 500 km to mi'
OMARCHY_LOOK_SETTINGS=1 OMARCHY_LOOK_TAB=1
```

See `docs/HYPRLAND-CHECKLIST.md` for live focus, input and compositor verification; the new surface is `750 × 475` on layer-shell and uses the same `omarchy-launcher` namespace for Hyprland blur.

## Verification notes (2026-12-28)

- `./bin/test`: 5/5 suites pass, no compiler warnings; `qmllint --unqualified disable src/Main.qml src/SettingsView.qml` clean.
- Offscreen sample hidden PSS, fresh: **29,279 kB** (~28.6 MiB; RSS 76,056 kB). After 80 show/hide cycles: **34,019 kB** (~33.2 MiB; RSS 81,352 kB), versus the previous 33,870 kB baseline (+149 kB, under the 40 MiB target).
- Offscreen sample warm show/hide `frameSwapped` proxy (`opens=80`): median **0.165 ms**, p95 **0.598 ms**, max **9.52 ms** (previous recorded 0.12 ms / 0.19 ms; still far below the 30 ms warm-open target).
- Live hidden PSS (`serve --start-hidden --no-tray`, real data, temp socket): **30,550 kB** (~29.8 MiB; RSS 73,516 kB), under the 40 MiB target.
- Live layer check (`--sample --backend software`, isolated socket): layer `omarchy-launcher` mapped on `eDP-1` at overlay level 3, `393, 207`, **750 × 475**.
- Not run in this pass: the full interactive `docs/HYPRLAND-CHECKLIST.md` matrix (100 live cycles, fullscreen/mixed-scale/lock focus checks) and compositor presentation timing. The live desktop's existing launcher daemon was left running and untouched.
