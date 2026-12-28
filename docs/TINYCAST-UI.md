# Tinycast UI/UX Profile

**Source:** [tinycast.dev](https://tinycast.dev/) and the open-source [abue-ammar/tinycast](https://github.com/abue-ammar/tinycast) macOS launcher (AGPL-3.0). Its `docs/ui.md`, `docs/features/palette.md`, `Tinycast/DesignSystem/Theme.swift`, `Tinycast/Palette/RootPaletteView.swift` and the current README/source screenshots were used as the design reference; no Tinycast code is vendored here and the implementation is original QML built on Qt Quick.

This is the current launcher UI profile for every theme. `themeId` still selects a base palette family and light/dark appearance, but geometry, typography, the monochrome alpha ramp and the floating-panel grammar are shared.

## Design principles

1. **Surface = scrim over behind-window blur.** One translucent scrim, no solid canvas or hard chrome. Hyprland's `omarchy-launcher-blur` layer rule provides the blur behind the `layer-shell-qt` surface.
2. **One monochrome alpha ramp.** Ink is white on dark or black on light at fixed stops; there are no opaque grays on the surface.
3. **Floating bars, not chrome.** The search header and footer are transparent overlays; the list fills the panel and passes beneath them.
4. **Edges dissolve, they do not clip.** Rows fade as they pass under the header/footer instead of ending at hard bar boundaries.
5. **Glass only on floating controls.** The footer menu button, Actions pill and in-window popovers use a translucent fill and bright rim; the main palette surface stays a flat scrim.
6. **Icons carry the color.** Result icons use rounded gradient tiles (or real XDG app icons); interface chrome uses monochrome 24×24 stroke SVG paths rendered with `QtQuick.Shapes`, retaining the system accent only for semantic controls.
7. **macOS text scale, not iOS.** Tinycast's current SwiftUI source uses macOS text styles (`body` 13, `callout` 12, `subheadline` 11, `caption` 10, search 20, calculator values 22). Inter approximates SF Pro with tuned tracking (`-0.35` on 20px search text, `-0.25` on 22px calculator values); Inter Display's extra TTC face is not loaded (it added ~4 MiB PSS).

## Geometry

| Property | Value |
| --- | --- |
| Palette panel | `750 × 475`; default `26px` radius drawn as a superellipse-like continuous corner (`SmoothPanel`, 13 sample points per corner) on the main palette; Settings uses a rounded `26px` surface. Explicit radius overrides `0/4/8/12/16` still work |
| Header | `36px` row, `10px` top padding, `16px` outer gutter, `22px` icon slot, `12px` icon-to-field gap; header accessories are `28px` high with `8px` radius (emoji category pill in emoji mode, `Settings Ctrl+,` button on the main screen) |
| Search icon | `18px` medium, secondary ink |
| Search field | `20px` regular, `-0.35` tracking, white/black primary ink, tertiary `40%`/`42%` placeholder |
| List inset | `8px` horizontal, `4px` top padding, `8px` bottom padding; header/footer overlay |
| Section header | `11px` medium, `14px` line height, secondary ink, `4px` under; `12px` above every header except the first |
| Result row | `38px` high, `10px` radius, `8px` horizontal content inset, `10px` icon-to-title gap |
| Result icon | `26px` tile (26% corner ratio), real app icon or gradient tile with a `24×24` stroke icon at ~58% size |
| Row title / secondary | `13px` regular primary / `12px` regular secondary (subtitle, kind label, trailing context) |
| Calculator lead card | `108px` high, `10px` radius, `22px` values with `-0.25` tracking, `15px` arrow, `10px` badge text in `17px` pills |
| Emoji grid | `16px` left / `8px` right inset, `8px` gaps, 8 square cells, `16px` header inset, `12px` cell radius, white 2px selection ring + 1px inner ink border |
| Footer | `52px` overlay; `36px` rounded-square menu button (`10px` radius) at `8px` inset; `36px` Actions pill at `8px` from the right with a `28px` inner button and `4px` padding |
| Keycap chip | `18px` high, `6px` radius, `10px` regular, outline border or `10%` control surface |
| Popover menu | `16px` radius, `8px` margin, `36px` rows at `10px` radius, `20px` glyph slot, `8px` row icon gap, `11px` header, `38px` search row, capped at 5.5 rows; `320px` actions, `276px` app menu, `220px` emoji categories |
| Settings | `232px` sidebar, `52px` toolbar, `10px` grouped cards, `13px` titles, `12px` secondary text, `11px` section labels, `32 × 18` switches |

## Color tokens (`Theme` tiny* properties)

Dark values are Tinycast's frozen literals; light values invert the ink.

| Token | Dark | Light |
| --- | --- | --- |
| `tinyScrim` | black 40% | white 55% |
| `tinyTextPrimary` | white 100% | black 100% |
| `tinyTextSecondary` | white 60% | black 60% |
| `tinyMenuSymbol` | white 70% | black 70% |
| `tinyTextTertiary` | white 40% | black 42% |
| `tinySelection` | white 10% | black 9% |
| `tinyHover` | white 5% | black 4.5% |
| `tinyMenuHover` | white 10% | black 9% |
| `tinySeparator` | white 10% | black 12% |
| `tinyControlSurface` | white 10% | black 8% |
| `tinyControlHover` / `tinyControlPressed` | white 16% / 24% | black 14% / 20% |
| `tinyControlBorder` | white 20% | black 18% |
| `tinyCardFill` / `tinyCardStroke` | white 5% / 10% | black 4% / 10% |
| `tinyGlassFill` / `tinyGlassBorder` | white 16% / 21% | white 80% / black 12% |
| `tinyMenuBackground` / `tinyMenuBorder` | `#262626` 96% / white 18% | `#fafafa` 96% / black 12% |
| `tinyEmojiCell` | white 4.5% | black 4% |
| `tinyEmojiHoverBorder` / `tinyEmojiSelectionBorder` | white 42% / 92% | black 34% / 72% |
| `tinyAccent` | `#0a84ff` | `#007aff` |
| `tinySettingsBackground` / `tinySettingsSidebar` | `#1e1e1e` / `#252525` | `#f2f2f4` / `#e9e9eb` |
| `tinySettingsCard` | `#262626` | `#ffffff` |

Legacy ReUI/T3 palette tokens remain for compatibility and diagnostics; the palette QML reads the `tiny*` tokens.

## Interaction and screen mapping

| Tinycast | Omarchy Launcher |
| --- | --- |
| `⌥Space` launcher, `esc` clears search, goes back one screen, then closes | `Alt+Space` toggle; `Escape` clears an in-menu query, then closes the menu; on a mode screen it clears the sub-query, then exits the mode; on the main screen it clears the query, then dismisses and restores focus |
| `⌘K` Actions popover with bottom search field | `Ctrl+K` glass popover anchored bottom-right (`320px`), header = selected item, `13px` action rows with `20px` stroke icons, per-action shortcut chips, `Alt+<key>` shortcuts, and its own bottom `Search for actions…` field |
| Footer menu button with app menu | Footer menu button opens the `276px` app menu (`Settings`, `Refresh index`, `Reset ranking`, plus enabled search-mode rows: `Search files`, `Emoji & symbols`, `Clipboard history`, `Search bookmarks`, `Search Google`) with its own search field |
| Floating Actions capsule | Footer glass pill carries `Actions Ctrl K`; the selected result still activates from `Enter` / double-click / row tap, and the standalone Launch/Open Application footer button is omitted |
| Emoji category dropdown in header | Header accessory shows the current category (`grid`/chevron icons) and opens a `220px` searchable category popover; the grid uses Tinycast's square tiles, selection ring and `11px` section header |
| Calculator lead card | First-row calculator entry renders as a `108px` two-column lead card with expression/result, arrow and `Kilometers`/`Miles`-style unit pills; `Calculator` section header is shown above it |
| Inline section headers and counts | Group labels are sentence-cased (`Application`, `System Action`, `System Setting`, `Search`) and split `Label · count` into title + tertiary count; filtered queries show a synthetic `Results` section |
| Mode search screens | Typing an app-menu mode prefix or choosing its row enters a focused search screen: the prefix (`em `, `f `, `b `, `g `, clipboard) stays hidden behind the mode placeholder and header becomes a back chevron; empty Backspace clears the sub-query and then exits the mode; `Escape` clears the sub-query before exiting the mode |
| Settings grouped Form window | `Ctrl+,` or the header hint opens the lazy-loaded Settings window: `232px` sidebar with search and sectional navigation (`Bookmarks`, `Search`, `Appearance`, `General`, `Shortcuts`), toolbar history/title, grouped cards, native-style switches and chips |

List scrollbars stay hidden at rest and appear at `42%` ink opacity while scrolling (the thin thumb remains in the tree for tests). Floating overlay controls (header accessories and back chevron, footer menu circle and action capsule, popover rows and the click-away layer) use `TapHandler.WithinBounds` so they grab exclusively on press: a result row underneath the footer or behind a popover cannot also activate from the same click, while result rows and popover lists keep normal scroll/drag behavior. Focusing a window result or restoring the previous window on cancel preserves the pointer position (the Hyprland focus dispatch is paired with an atomic cursor restore while `follow_mouse` is temporarily disabled), and hiding the palette clears transient in-window menus, HUD and scroll state before the next open. The palette keeps the existing input/focus safety invariants: query-generation cancellation, stable selected identity, focus restoration, `Ctrl+K`/`Ctrl+,`/`Esc` handling and `SUPER + SPACE` independence.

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
OMARCHY_LOOK_QUERY='500 km to mi'
OMARCHY_LOOK_QUERY='zzzzzz'   # empty state
OMARCHY_LOOK_SETTINGS=1 OMARCHY_LOOK_TAB=1
```

See `docs/HYPRLAND-CHECKLIST.md` for live focus, input and compositor verification; the new surface is `750 × 475` on layer-shell and uses the same `omarchy-launcher` namespace for Hyprland blur.

## Verification notes (2026-12-28)

- `./bin/test`: 5/5 suites pass, no compiler warnings; `qmllint --unqualified disable src/Main.qml src/SettingsView.qml` clean. Includes regression checks that shrink the test window so a result row sits under the footer menu button and verify tapping the button opens the app menu without activating the row, and that hiding the palette clears transient popovers.
- Offscreen sample hidden PSS, fresh: **30,410 kB** (~29.7 MiB; RSS 76,420 kB). After 80 show/hide cycles: **36,145 kB** (~35.3 MiB; RSS 83,420 kB), versus the pre-Tinycast recorded after-cycles baseline of 33,870 kB (+2,275 kB / +2.2 MiB), still under the 40 MiB target in the offscreen sample workload.
- Offscreen sample warm show/hide `frameSwapped` proxy (`opens=80`, 20 warmups + 60 measured): median **0.148 ms**, p95 **0.479 ms**, max **10.79 ms** (previous recorded 0.165 ms / 0.598 ms; far below the 30 ms warm-open target).
- Isolated live Wayland hidden PSS (single instance, real data, temp socket, `--no-tray`, 3 s settle): Tinycast build **44,350 kB** (~43.3 MiB; RSS 77,928 kB; Private_Dirty 18,648 kB) versus pre-Tinycast `master` **42,105 kB** (~41.1 MiB; RSS 74,804 kB; Private_Dirty 16,760 kB) on the same session: **+2,245 kB (+2.2 MiB)** regression from the larger scene and `QtQuick.Shapes` icon/SmoothPanel geometry. Both are above the 40 MiB target in this live Wayland session (the earlier 30.5 MiB figure was taken while another launcher instance shared library pages, so it was not an isolated single-process PSS).
- Live layer check (`--sample --backend software`, isolated socket): layer `omarchy-launcher` mapped on `eDP-1` at overlay level 3, `393, 207`, **750 × 475**.
- Not run in this pass: the full interactive `docs/HYPRLAND-CHECKLIST.md` matrix (100 live cycles, fullscreen/mixed-scale/lock focus checks) and compositor presentation timing. The live desktop's launcher service was switched to the worktree binary for `Alt+Space` testing; rollback is the `master` binary at `/home/sharad/Work/omarchy-launcher/build/omarchy-launcher`.
