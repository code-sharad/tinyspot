# T3 Code UI/UX Checklist — Applied to Omarchy Launcher

**Source:** T3 Code (`pingdotgg/t3code`) UI principles from its web UI docs (`docs/internals/10_web-ui.md`), UI-consistency review rules (`.macroscope/check-run-agents/ui-consistency.md`), the UI overhaul (PR #24865), and the design-system discussion (#27634).

**Scope:** `src/Main.qml` and `src/SettingsView.qml`. The ReUI theme profile (`theme.reui` — **ReUI Light** / **ReUI Dark**) carries the T3-style visual tokens; other Omarchy/Hyprland themes keep their existing look, with the accessibility and keyboard additions applying everywhere.

Each item can be verified against the QML or by running the checks at the end.

## 1. Visual direction

- [x] **Calm, neutral chrome.** Surfaces and text come from `Theme` tokens (`background`, `surface`, `foreground`, `muted`, `border`, `ring`). ReUI Light/Dark define the neutral ramp; widgets do not hard-code hex colors.
- [x] **Color is a signal, not decoration.** Hue is used only for status/destructive semantics (`theme.warning`, `theme.danger`), state/selection (`theme.accent` fill for active chips/switch/action pill), and identity (theme swatches, app icons).
- [x] **Hairlines over shadows.** Depth comes from 1px `theme.border` / `theme.borderSubtle` and surface steps; the ReUI frame uses the double-hairline shell (`theme.frame` gutter + inner panel), with no shadow stacks.
- [x] **Neutral rows stay neutral.** Selected rows use `theme.selection`; inactive icons/text stay muted (`theme.muted`, `theme.dim`) and brighten on hover/selection.
- [x] **Typography.** Inter via `theme.uiFontFamily` (Adwaita Sans/monospace fallback), monospace only for code, paths, keycap glyphs, and diagnostics. Title 13px medium, metadata 12px, eyebrow labels 11px medium with tracking ~1.2px. Read titles/rows are dimmed relative to selected/hovered rows.
- [x] **Radius ladder.** Cards/panels 10–14px, inputs/controls 10px, buttons/chips 8px, rows/keycaps 6px, switches and status dots fully rounded. Derived from `cardRadius` so a corner-radius override still works.
- [x] **Spacing.** 4px-based rhythm: 36px rows (32px compact), 56px header, 8/12/16/24px padding steps, 32px inputs, 28px chips, 40px footer.

## 2. Interaction principles

- [x] **One state model.** Stateful rows/tiles/controls: selected = `theme.selection` (neutral fill, no accent border in ReUI), unselected hover = `theme.selectionHover`. One-shot quiet buttons hover with `theme.pill`; active chips/switch use the solid `theme.accent` fill. Hover never looks selected.
- [x] **Chosen tiles are marked.** Selected theme tiles show the primary-tinted surface plus a trailing check mark (`\u{F012C}`), matching T3's design-system decision; no loud border.
- [x] **Inputs rest flat.** Search is one 36px flat shell (10px radius, 1px border) with one placeholder sentence per mode; the composer/input never stacks dividers or decorative controls.
- [x] **Visible focus on everything keyboard-reachable.** Shared `FocusRing` in Settings and `searchRing` in the main view: `theme.ring` border + 3px outer ring at 50% opacity. Applied to search, settings inputs, `FocusRing`-equipped controls; never `outline: none` without a replacement.
- [x] **Real controls, keyboard operable.** Settings is keyboard-traversable with Tab: sidebar tabs, setting rows/switches, browser rows, action chips, theme tiles, Back, Esc, Reset defaults, and Apply to desktop activate with `Space`/`Return`/`Enter`; the view grabs focus on open. Tab moves focus out of the search field into the visible settings controls, and closing returns focus to the search field.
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

## 5. T3 patterns intentionally not applied (yet)

- **Motion token (150ms ease / panel slide):** skipped for latency and software rendering; could become an opt-in Appearance setting later.
- **"Settled / Snooze" inbox semantics, pop-out windows, PR rows:** T3 thread-management features with no launcher equivalent.
- **Text direction (`dir="auto"` / `dir="ltr"`):** QML `Text` has no direct equivalent; revisit if RTL locales become a target.
- **`Components/ui`-style global primitive library:** deferred until a third QML surface exists; current components are file-local and consistent within their scope.
