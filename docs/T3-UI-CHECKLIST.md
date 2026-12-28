# T3 Code UI/UX Checklist — Applied to Omarchy Launcher

**Source:** T3 Code (`pingdotgg/t3code`) UI principles from its web UI docs (`docs/internals/10_web-ui.md`), UI-consistency review rules (`.macroscope/check-run-agents/ui-consistency.md`), the UI overhaul (PR #24865), and the design-system discussion (#27634).

**Scope:** `src/Main.qml` and `src/SettingsView.qml`. The ReUI theme profile (`theme.reui` — **ReUI Light** / **ReUI Dark**) carries the T3-style visual tokens; other Omarchy/Hyprland themes keep their existing look, with the accessibility and keyboard additions applying everywhere.

Each item can be verified against the QML or by running the checks at the end.

## 1. Visual direction

- [x] **Calm, neutral chrome.** Surfaces and text come from `Theme` tokens (`background`, `surface`, `foreground`, `muted`, `border`, `ring`). ReUI Light/Dark define the neutral ramp; widgets do not hard-code hex colors.
- [x] **Color is a signal, not decoration.** Hue is used only for status/destructive semantics (`theme.warning`, `theme.danger`), state/selection (`theme.accent` fill for active chips/switch/action pill), and identity (theme swatches, app icons).
- [x] **Hairlines over shadows.** Depth comes from 1px `theme.border` / `theme.borderSubtle` and surface steps; the ReUI frame uses the double-hairline shell (`theme.frame` gutter + inner panel), with no shadow stacks.
- [x] **Neutral rows stay neutral.** Selected rows use `theme.selection`; inactive icons/text stay muted (`theme.muted`, `theme.dim`) and brighten on hover/selection.
- [x] **Typography.** Inter via `theme.uiFontFamily` (Adwaita Sans/monospace fallback), monospace only for code, paths, keycap glyphs, and diagnostics. Title 13px medium, metadata 12px, eyebrow labels 11px medium with tracking ~1.2px. Metadata stays on `theme.muted`/`theme.dim`; selected text brightens to `theme.foregroundBright`.
- [x] **Radius ladder.** Cards/panels 10–14px, inputs/controls 10px, buttons/chips 8px, rows/keycaps 6px, switches and status dots fully rounded. Derived from `cardRadius` so a corner-radius override still works.
- [x] **Spacing.** 4px-based rhythm: 36px rows (32px compact), 56px header, 8/12/16/24px padding steps, 32px inputs, 28px chips, 40px footer.

## 2. Interaction principles

- [x] **One state model.** Stateful rows/tiles/controls: selected = `theme.selection` (neutral fill, no accent border in ReUI), unselected hover = `theme.selectionHover`. One-shot quiet buttons hover with `theme.pill`; active chips/switch use the solid `theme.accent` fill. Hover never looks selected.
- [x] **Chosen tiles are marked.** Selected theme tiles show the primary-tinted surface plus a trailing check mark (`\u{F012C}`), matching T3's design-system decision; no loud border.
- [x] **Inputs rest flat.** Search is one 36px flat shell (10px radius, 1px border) with one placeholder sentence per mode; the composer/input never stacks dividers or decorative controls.
- [x] **Visible focus on everything keyboard-reachable.** Shared `FocusRing` in Settings and `searchRing` in the main view: `theme.ring` border + 3px outer ring at 50% opacity. Applied to search, settings inputs, `FocusRing`-equipped controls; never `outline: none` without a replacement.
- [x] **Real controls, keyboard operable.** Settings is keyboard-traversable with Tab: sidebar tabs, setting rows/switches, browser rows, action chips, theme tiles, Back, Esc, Reset defaults, and Apply to desktop activate with `Space`/`Return`/`Enter`; the view grabs focus on open. Tab moves focus from the Settings root into the first visible control, and closing returns focus to the search field.
- [x] **Accessible names.** Icon-only buttons and custom controls carry `Accessible.role`, `Accessible.name`, checkable/selected state, and `Accessible.onPressAction` where supported (`^K` chip, gear, clear, emoji tabs/cells, result/action rows, footer hints, settings controls/inputs).
- [x] **Hover affordances are honest.** Clickable hints/chips/buttons show a hover fill or brighter label; no hover-only required action. No hover-only functionality was added.
- [x] **Empty states are calm.** 40px muted icon tile + 13px title + 12px muted explanation (`Main.qml` empty state), center-aligned, no illustration/noise.
- [x] **No motion on the keystroke path.** Panels, rows, hover states, and selections switch instantly (appropriate for software rendering and the latency budget); no decorative loops or spring animations. Deliberate deviation from T3's 150ms web transitions — see `docs/PERFORMANCE.md`.
- [x] **No decorative chrome.** No gradients in ReUI (legacy themes keep their gradient), no badges/glows/pulsing elements, no ornamental dividers.

## 3. Design-system engineering

- [x] **Shared primitives over one-off controls.** QML components own their look and state: `KeyCap` (Main); `FocusRing`, `ToggleSwitch`, `SettingRow`, `SectionLabel`, `ActionChip`, `NavItem`, `SmallKeyCap` (Settings). Extend a component with a property/signal instead of restyling at call sites.
- [x] **Styling lives in the owning component.** Semantic `Theme` tokens are bound in the component; no global stylesheet overrides.
- [x] **Consistent selected/hover tokens across both views.** `theme.selection` / `theme.selectionHover` / `theme.accent` / `theme.ring` are the only state fills for selection, hover, primary action, and focus.
- [x] **ReUI profile isolated.** Existing Follow Omarchy / Graphite Dark / Paper Light / Omarchy themes keep their current appearance; new focus/keyboard/accessibility behavior is additive.
- [ ] **Next (optional):** extract the shared controls into a `ui/` QML module imported by both views if a third QML screen is added; today they are inline components repeated only in the two-glyph KeyCap pair.

## 4. Verification

Run before closing UI changes:

```bash
./bin/test
/usr/lib/qt6/bin/qmllint --unqualified disable src/Main.qml src/SettingsView.qml
```

Regression coverage added: `qmlSettingsViewLazyLoadsAndEscapeReturnsCleanly` opens Settings, asserts the settings root takes focus, and asserts Tab moves active focus to the first control.

Visual checks (offscreen, software renderer):

```bash
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
  OMARCHY_LOOK_THEME=reui OMARCHY_LOOK_SETTINGS=1 OMARCHY_LOOK_TAB=1 \
  OMARCHY_LOOK_SCREENSHOT=/tmp/reui-light-appearance.png \
  ./build/omarchy-launcher --sample serve
```

For live focus/visibility checks, run `docs/HYPRLAND-CHECKLIST.md`; memory/latency claims follow `docs/PERFORMANCE.md`.

## 5. T3 Code Dark built-in theme

`T3 Code Dark` (`themeId: "t3-dark"`, `Theme::t3() == true`) implements T3 Code's dark palette from `packages/shared/src/themePalettes.ts` (`T3_CODE_DARK_THEME_COLORS`) in `src/theme.cpp::applyT3DarkPalette()`.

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

Profile behavior (`theme.t3`, implemented in `Main.qml` and `SettingsView.qml`):

- Single clean `#0a0a0a` window surface with a 1px `#191919` border and 12px window radius (the ReUI double-hairline frame is skipped).
- Search is a single full-row input: the 60px header row itself is the field with 20px horizontal padding, a 17px search icon, 15px text, and no inner box, background panel, border, or focus ring. Settings text fields use borderless `#1e1e1e` fills in T3 Code Dark.
- Result rows: 44px slot with a 40px bar (8px radius) and 4px gap between bars, 24px content gutter, 13px medium titles, `#818181` metadata, a white-10% selected overlay and white-5.5% hover overlay so rows stay legible on the blurred glass. Bars stop 14px from the right edge, leaving a 6px gutter before the 3px scrollbar (itself 5px from the edge). The selected action pill is 24px T3 blue with white text, 4px radius (nested under the 8px bar with 8px padding, clamped at the 4px minimum), inset 8px from the bar top, bottom, and right; unselected chevrons sit 12px from the bar edge.
- Category sections use consistent spacing: 12px below the header hairline, 26px for the first section label, then 40px section headers with an inset hairline aligned to the 24px content gutter before every later section.
- Navigation labels are sentence case, 12px medium, no wide tracking.
- Settings sidebar is true black (`#000000`) with a `#191919` divider; cards are `#111111` with `#191919` hairlines; inputs are `#1e1e1e` with focus ring; checked switches and active chips use `#346bf1`.
- Selected theme tiles use the blue-tinted `#121b34` fill plus a `#346bf1` check mark.
- **Frosted glass:** the T3 canvas, sidebar, cards, keycaps and inputs are translucent (`background`/`frame` 84% alpha, `surface` 68%, inputs 78%); selection/hover are white overlays at 10% / 5.5% alpha. Blur is done by the compositor, not by Qt: the Hyprland config matches the layer namespace `omarchy-launcher` with `blur = true, ignore_alpha = 0.25` (layer rule `omarchy-launcher-blur`). The 680×520 surface is blurred by Hyprland only while mapped; the app still renders with the same `software` backend and has no in-app blur pass. `./bin/test` + a warm 21-open toggle run measured `frameSwapped` median ~1.8 ms (p95 ~3.6 ms) and hidden idle memory stayed ~45 MiB PSS on the live desktop.

ReUI Light/Dark, Graphite Dark, Paper Light, Follow Omarchy and installed Omarchy themes remain available and unchanged.

## 6. T3 patterns intentionally not applied (yet)

- **Motion token (150ms ease / panel slide):** skipped for latency and software rendering; could become an opt-in Appearance setting later.
- **"Settled / Snooze" inbox semantics, pop-out windows, PR rows:** T3 thread-management features with no launcher equivalent.
- **Text direction (`dir="auto"` / `dir="ltr"`):** QML `Text` has no direct equivalent; revisit if RTL locales become a target.
- **`Components/ui`-style global primitive library:** deferred until a third QML surface exists; current components are file-local and consistent within their scope.
