# T3 Code UI/UX Checklist — Applied to TinySpot

**Source:** T3 Code (`pingdotgg/t3code`) UI principles from its web UI docs (`docs/internals/10_web-ui.md`), UI-consistency review rules (`.macroscope/check-run-agents/ui-consistency.md`), the UI overhaul (PR #24865), and the design-system discussion (#27634).

**Scope:** `src/Main.qml` and `src/SettingsView.qml`. **Historical:** the geometry and palette profile below has been superseded by the [Tinycast UI/UX profile](TINYCAST-UI.md); the T3 Code Dark color preset and general interaction/accessibility rules still apply.

Each item can be verified against the QML or by running the checks at the end.

## 1. Visual direction

- [x] **Calm, neutral chrome.** Surfaces and text come from `Theme` tokens (`background`, `surface`, `foreground`, `muted`, `border`, `ring`). TinySpot Light/Dark (using the ReUI Light/Dark palettes) define the neutral ramp; widgets do not hard-code hex colors.
- [x] **Color is a signal, not decoration.** Hue is used only for status/destructive semantics (`theme.warning`, `theme.danger`), state/selection (`theme.accent` fill for active chips/switch/action pill), and identity (theme swatches, app icons).
- [x] **Hairlines over shadows.** Depth comes from 1px `theme.border` / `theme.borderSubtle` and surface steps; one clean window surface with no shadow stacks.
- [x] **Neutral rows stay neutral.** Selected and hovered rows use translucent state overlays from `theme.selection` / `theme.selectionHover` so they stay consistent over the blurred backdrop; inactive icons/text stay muted (`theme.muted`, `theme.dim`) and brighten on hover/selection.
- [x] **Typography.** Inter via `theme.uiFontFamily` (Adwaita Sans/monospace fallback), monospace only for code, paths, keycap glyphs, and diagnostics. Title 13px medium, metadata 12px, section labels 12px medium sentence case with no wide tracking. Metadata stays on `theme.muted`/`theme.dim`; selected text brightens to `theme.foregroundBright`.
- [x] **Radius ladder.** Effective window radius follows `Theme::radius` (Hyprland `decoration:rounding` in Auto, or the 0–16 override), 10px cards/panels, 8px controls/rows bars, 6px rows/keycaps, 4px action pill, switches fully rounded. Derived from `cardRadius` so a corner-radius override still works.
- [x] **Spacing.** 4px-based rhythm: 60px header, 44px row slot (40px bar + 4px gap), 32px inputs, 28px chips, 40px footer, 24px content gutters.

## 2. Interaction principles

- [x] **One state model.** Stateful rows/tiles/controls: selected = `theme.selection`, unselected hover = `theme.selectionHover` (white overlays in dark themes, ink overlays in light themes). One-shot quiet buttons hover with `theme.pill`; active chips/switch use the solid `theme.accent` fill. Hover never looks selected.
- [x] **Chosen tiles are marked.** Selected theme tiles show the `accentSoft` tinted surface plus a trailing check mark (`\u{F012C}`); no loud border.
- [x] **Inputs rest flat.** The 60px header row is itself the full-row input with 24px horizontal padding and no inner box/border; settings text fields are flat borderless fills. One placeholder sentence per mode.
- [x] **Visible focus on keyboard-reachable controls.** Shared `FocusRing` in Settings: `theme.ring` border + 3px outer ring at 50% opacity, applied to buttons, rows, chips, tabs, theme tiles, and switches. T3 borderless text inputs intentionally rely on the text caret and flat `surfaceElevated` fill rather than an outer ring (deliberate flat-input deviation, aligned with T3 Code Dark styling).
- [x] **Real controls, keyboard operable.** Settings is keyboard-traversable with Tab: sidebar tabs, setting rows/switches, browser rows, action chips, theme tiles, Back, Esc, Reset defaults, and Apply to desktop activate with `Space`/`Return`/`Enter`; the view grabs focus on open. Tab moves focus from the Settings root into the first visible control, and closing returns focus to the search field.
- [x] **Accessible names.** Icon-only buttons and custom controls carry `Accessible.role`, `Accessible.name`, checkable/selected state, and `Accessible.onPressAction` where supported (`^K` chip, gear, clear, emoji tabs/cells, result/action rows, footer hints, settings controls/inputs).
- [x] **Hover affordances are honest.** Clickable hints/chips/buttons show a hover fill or brighter label; no hover-only required action. No hover-only functionality was added.
- [x] **Empty states are calm.** 40px muted icon tile + 13px title + 12px muted explanation (`Main.qml` empty state), center-aligned, no illustration/noise.
- [x] **No motion on the keystroke path.** Panels, rows, hover states, and selections switch instantly (appropriate for software rendering and the latency budget); no decorative loops or spring animations. Deliberate deviation from T3's 150ms web transitions — see `docs/PERFORMANCE.md`.
- [x] **No decorative chrome.** No gradients, badges, glows, pulsing elements, or ornamental dividers.

## 3. Design-system engineering

- [x] **Shared primitives over one-off controls.** QML components own their look and state: `KeyCap` (Main); `FocusRing`, `ToggleSwitch`, `SettingRow`, `SectionLabel`, `ActionChip`, `NavItem`, `SmallKeyCap` (Settings). Extend a component with a property/signal instead of restyling at call sites.
- [x] **Styling lives in the owning component.** Semantic `Theme` tokens are bound in the component; no global stylesheet overrides.
- [x] **Consistent selected/hover tokens across both views.** `theme.selection` / `theme.selectionHover` / `theme.accent` / `theme.ring` are the only state fills for selection, hover, primary action, and focus.
- [x] **One layout profile for every palette.** Follow Omarchy, TinySpot Light/Dark (ReUI Light/Dark palettes), Graphite Dark, Paper Light, T3 Code Dark and installed Omarchy themes all render the same T3 layout/geometry; the theme choice changes only color tokens and light/dark glass opacity.
- [x] **Frosted glass on every theme.** `applyGlassTokens()` in `src/theme.cpp` assigns the same compositor-blur-ready alpha ladder to every palette: dark canvas/sidebar 84%, cards 68%, inputs 78%, chips 75%, overlays white 10%/5.5%; light canvas/sidebar 86%, cards 63%, inputs 80%, chips 76%, overlays ink 7%/3.5%.
- [ ] **Next (optional):** extract the shared controls into a `ui/` QML module imported by both views if a third QML screen is added; today they are inline components repeated only in the two-glyph KeyCap pair.

## 4. Verification

Run before closing UI changes:

```bash
./bin/test
/usr/lib/qt6/bin/qmllint --unqualified disable src/Main.qml src/SettingsView.qml
```

Regression coverage: `qmlSettingsViewLazyLoadsAndEscapeReturnsCleanly` (lazy load, Settings focus, Tab traversal, Escape return), `qmlSettingsToggleSwitchesToggleOnceOnClick` (single toggle via switch/row click), `qmlSettingsFocusNotStolenByQueuedFocusSearch` (`settings` IPC/focus race), and `qmlAutoRadiusDiagnosticsAndSettingsPolish` (radius, status note, prefix sync). Prefix collision, path validation, theme parser/watcher, sample display settings, adaptive-ranking notification, and footer overflow tests live in `tests/polish_tests.cpp` and `tests/launcher_tests.cpp`.

Visual checks (offscreen, software renderer):

```bash
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
  OMARCHY_LOOK_THEME=tinyspot OMARCHY_LOOK_APPEARANCE=light OMARCHY_LOOK_SETTINGS=1 OMARCHY_LOOK_TAB=1 \
  OMARCHY_LOOK_SCREENSHOT=/tmp/reui-light-appearance.png \
  ./build/tinyspot --sample serve
```

For live focus/visibility checks, run `docs/HYPRLAND-CHECKLIST.md`; memory/latency claims follow `docs/PERFORMANCE.md`.

## 5. T3 Code layout profile and theme palettes

All themes share the T3 Code profile in QML. `T3 Code Dark` (`themeId: "t3-dark"`) implements T3 Code's dark palette from `packages/shared/src/themePalettes.ts` (`T3_CODE_DARK_THEME_COLORS`) in `src/theme.cpp::applyT3DarkPalette()`:

| Launcher token | T3 Code Dark value | T3 Code role |
| --- | --- | --- |
| `background` / `backgroundBottom` | `#0a0a0a` | canvas / chrome / toolbar |
| `frame` | `#000000` | sidebar background |
| `surface` | `#111111` | card / surface |
| `surfaceElevated` | `#1e1e1e` | input / elevated field |
| `pill` / `keycap` | `#141414` / `#111111` | accent surface, keycaps |
| `pillBorder` / `keycapBorder` | `#262626` / `#1e1e1e` | control outlines |
| `foreground` / `foregroundBright` | `#f5f5f5` / `#ffffff` | primary text |
| `muted` / `dim` | `#a3a3a3` / `#818181` | sidebar-muted / placeholder-muted text |
| `selection` / `selectionHover` | white 10% / white 5.5% | active row / row hover lift on glass |
| `border` / `borderSubtle` | `#191919` / `#141414` | hairline borders |
| `accent` / `accentForeground` | `#346bf1` / `#ffffff` | primary action, focus ring, switch |
| `ring` | `#346bf1` | focus border + 3px 50% ring |
| `accentSoft` / `accentBorder` | `#121b34` / `#24345f` | selected theme tile tint |
| `warning` / `warningSoft` / `warningBorder` | `#ffb900` / `#312108` / `#5c4208` | status banner |
| `danger` | `#ff6467` | error / destructive |

Profile behavior (applied identically to every theme; only token colors differ):

- Single clean window surface with a 1px `theme.border` outline; window radius follows effective `Theme::radius` (Auto tracks Hyprland `decoration:rounding`, override 0–16 overrides it); the old double-hairline frame and legacy gradient are no longer rendered.
- Search is a single full-row input: the 60px header row itself is the field with 24px horizontal padding, a 17px search icon, 15px text, and no inner box, background panel, border, or focus ring. Settings text fields use borderless `#1e1e1e` fills in T3 Code Dark; keyboard focus on those inputs is indicated by the text caret.
- Result rows: 44px slot with a 40px bar (8px radius) and 4px gap between bars, 24px content gutter, 13px medium titles, `#818181` metadata, a white-10% selected overlay and white-5.5% hover overlay so rows stay legible on the blurred glass. Bars stop 14px from the right edge, leaving a 6px gutter before the 3px scrollbar (itself 5px from the edge). The selected action pill is 24px T3 blue with white text, 4px radius (nested under the 8px bar with 8px padding, clamped at the 4px minimum), inset 8px from the bar top, bottom, and right; unselected chevrons sit 12px from the bar edge.
- Category sections use consistent spacing: 12px below the header hairline, 26px for the first section label, then 40px section headers with an inset hairline aligned to the 24px content gutter before every later section.
- Navigation labels are sentence case, 12px medium, no wide tracking.
- Settings sidebar uses `theme.frame` with a `theme.border` divider; cards use `theme.surface` with `theme.border` hairlines; inputs use `theme.surfaceElevated`; checked switches and active chips use `theme.accent`.
- Selected theme tiles use `theme.accentSoft` plus a check mark in `theme.accent`.
- **Frosted glass:** `applyGlassTokens()` makes canvas, sidebar, cards, keycaps and inputs translucent on every theme (dark: 84% / 68% / 78% / 75%; light: 86% / 63% / 80% / 76%); selection/hover are white overlays (dark 10% / 5.5%) or ink overlays (light 7% / 3.5%). Blur is done by the compositor, not by Qt: the Hyprland config matches the layer namespace `tinyspot` with `blur = true, ignore_alpha = 0.25` (layer rule `tinyspot-blur`). Blur intensity uses the desktop's frosted-glass `decoration.blur` (size 10, 3 passes); the 680×520 surface is blurred only while mapped, the app still renders with the `software` backend and has no in-app blur pass. Latest measured hidden idle memory is **29.7 MiB PSS** (`30,380 kB`) on the live desktop (fresh hidden daemon, real data, default tray); offscreen sample warm show/hide `frameSwapped` proxy is **0.12 ms median / 0.19 ms p95** (20 warmups + 60 measured). See [PERFORMANCE.md](PERFORMANCE.md#post-m0-live-check-2026-12-28) for method and caveats.

TinySpot Light/Dark (ReUI Light/Dark palettes), Graphite Dark, Paper Light, Follow Omarchy and installed Omarchy themes remain available; they now share this same T3 layout and frosted glass, with only their palette colors changing.

## 6. T3 patterns intentionally not applied (yet)

- **Motion token (150ms ease / panel slide):** skipped for latency and software rendering; could become an opt-in Appearance setting later.
- **"Settled / Snooze" inbox semantics, pop-out windows, PR rows:** T3 thread-management features with no launcher equivalent.
- **Text direction (`dir="auto"` / `dir="ltr"`):** QML `Text` has no direct equivalent; revisit if RTL locales become a target.
- **`Components/ui`-style global primitive library:** deferred until a third QML surface exists; current components are file-local and consistent within their scope.
