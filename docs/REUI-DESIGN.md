# ReUI Design System

**Source:** [reui.io](https://reui.io/) — homepage, component gallery, and compiled `style-nova` CSS, inspected in Chromium at 1440×1000 on 2026-12-28.
**Purpose:** Document the original design reference and TinySpot’s default **TinySpot Light** and **TinySpot Dark** palettes (the ReUI Light/Dark palettes). The current launcher geometry and surface tokens follow the [Tinycast UI/UX profile](TINYCAST-UI.md).

Values below come from the live CSS custom properties, computed styles, and measured element boxes. The compiled site defines the same colors twice (hex fallbacks and `lab()` values); sRGB hex values are listed here.

---

## 1. Design principles

1. **Monochrome first; color is a signal, never decoration.**
   The interface is almost entirely white, near-black, and neutral gray. Color appears only for charts, status dots, destructive actions, warnings, and product logos inside cards.
2. **Hierarchy comes from surfaces and hairlines, not heavy shadows.**
   The main ladder is `background → muted (#f5f5f5) → border (#e5e5e5) → foreground (#0a0a0a)`, with one-pixel lines doing most of the structural work. Shadows are tiny (`shadow-xs` = `0 1px 2px rgb(0 0 0 / .05)`), and popovers are the only larger elevation.
3. **Double-hairline framing.**
   Showcase frames are a muted outer shell (`2px` padding, `1px` border) around a white inner panel (`1px` border, `14px` radius). This gives depth without drop shadows.
4. **Rounded, but with a controlled radius ladder.**
   Small inline elements use `6px`; controls and site buttons `8–10px`; cards, frames, dialogs, and command surfaces `14px`; only badges, tabs, announcements, and switches are `9999px` pills.
5. **Inter everywhere, tight display type, compact UI type.**
   Display headings use semibold/bold Inter with `-0.025em` tracking; body copy stays at normal tracking with generous `1.6` line-height; controls are `14px/20px` medium; labels are `12px/16px` medium. Monospace is reserved for code.
6. **A strict 4px spacing rhythm.**
   Header `56px`, controls `32–36px`, icon buttons `32px`, command rows `36px`-scale, section rhythm `72–96px`, copy width `500–576px`.
7. **Quiet motion.**
   Color and border transitions run `150ms cubic-bezier(0.4, 0, 0.2, 1)`. Buttons press down `1px`. Popups enter/exit with opacity + `scale(0.95)` over `100–150ms`. No decorative loops.
8. **Visible, consistent keyboard focus.**
   Focus-visible replaces the border with `--ring` and adds a `3px` ring at `50%` ring color. The ring is never removed without a replacement.
9. **Texture only where it supports the composition.**
   The top of the marketing page has a `3px × 3px` hairline grid at `45%` opacity, masked to fade to transparent at `50vh`. It never appears behind dense controls or text blocks.

---

## 2. Color system

### 2.1 Core site palette (`--site-*`)

| Token | Light | Dark | Typical use |
| --- | --- | --- | --- |
| `background` | `#ffffff` | `#0a0a0a` | Page and panel canvas |
| `foreground` | `#0a0a0a` | `#fafafa` | Primary text, icons |
| `card` | `#ffffff` | `#171717` | Inset cards / settings rows in dark |
| `card-foreground` | `#0a0a0a` | `#fafafa` | Text on cards |
| `popover` | `#ffffff` | `#262626` | Floating surfaces, menus, dialogs |
| `popover-foreground` | `#0a0a0a` | `#fafafa` | Text on floating surfaces |
| `primary` | `#171717` | `#e5e5e5` | Filled CTA, active tab, checked switch, action pill |
| `primary-foreground` | `#fafafa` | `#171717` | Text/icon on primary |
| `secondary` | `#f5f5f5` | `#262626` | Secondary buttons, keycaps, muted chips |
| `secondary-foreground` | `#171717` | `#fafafa` | Text on secondary |
| `muted` | `#f5f5f5` | `#262626` | Selected command item, keycaps, hover fills |
| `muted-foreground` | `#696969` | `#a1a1a1` | Secondary copy, placeholders, labels |
| `accent` | `#f5f5f5` | `#404040` | Hover / highlighted menu item |
| `accent-foreground` | `#171717` | `#fafafa` | Text on accent |
| `destructive` | `#e40014` | `#ff6568` | Errors, destructive actions |
| `border` | `#e5e5e5` | `#ffffff1a` (10%) | Hairlines, cards, separators |
| `input` | `#e5e5e5` | `#ffffff26` (15%) | Input borders, dark outline fills |
| `ring` | `#a1a1a1` | `#737373` | Focus border + 3px focus ring at 50% |
| `surface` | `#f8f8f8` | `#161616` | Subtle recessed section / code surface |
| `surface-foreground` | `#0a0a0a` | `#a1a1a1` | Text on surface |
| `code-highlight` | `#f2f2f2` | `#262626` | Highlighted code line |
| `code-number` | `#747474` | `#a4a4a4` | Line numbers |
| `selection` | `#0a0a0a` | `#e5e5e5` | Text selection fill |
| `selection-foreground` | `#ffffff` | `#171717` | Selected text |
| `success` | emerald-500 | emerald-500 | Status dot / positive badge |
| `success-foreground` | emerald-900 | emerald-600 | Positive text |
| `info` | violet-500 | violet-500 | Informational status |
| `info-foreground` | violet-900 | violet-600 | Informational text |
| `warning` | yellow-500 | yellow-500 | Warning indicator |
| `warning-foreground` | yellow-900 | yellow-600 | Warning text |
| `invert` | zinc-900 | zinc-700 | Inverted blocks |
| `invert-foreground` | zinc-50 | zinc-50 | Text on inverted blocks |

**Sidebar tokens** mirror the core values: light `sidebar #fafafa`, `sidebar-foreground #0a0a0a`, `sidebar-primary #171717`, `sidebar-primary-foreground #fafafa`, `sidebar-accent #f5f5f5`, `sidebar-border #e5e5e5`, `sidebar-ring #a1a1a1`; dark `sidebar #171717`, `sidebar-foreground #fafafa`, `sidebar-primary #1447e6`, `sidebar-primary-foreground #fafafa`, `sidebar-accent #262626`, `sidebar-border #ffffff1a`, `sidebar-ring #525252`.

**Charts** are the only saturated, multi-hue element:

| Token | Light | Dark |
| --- | --- | --- |
| `chart-1` | `#f05100` | `#1447e6` |
| `chart-2` | `#009588` | `#00bb7f` |
| `chart-3` | `#104e64` | `#f99c00` |
| `chart-4` | `#fcbb00` | `#ac4bff` |
| `chart-5` | `#f99c00` | `#ff2357` |

### 2.2 Neutral ramp (practical working set)

| Step | Light surface | Dark surface | Role |
| --- | --- | --- | --- |
| 0 | `#ffffff` | `#0a0a0a` | Canvas / inner panel |
| 1 | `#fafafa` | `#161616` | Row hover (`muted` at ~45%), outer frame in dark |
| 2 | `#f5f5f5` | `#171717` | Muted fill, selected row, keycaps, outer frame light |
| 3 | `#e5e5e5` | `#262626` | Borders, input outline, dark muted fill |
| 4 | `#a1a1a1` | `#404040` | Ring (light), dark hover accent |
| 5 | `#737373` | `#737373` | Secondary / dim text, dark ring |
| 6 | `#696969` | `#a1a1a1` | Muted foreground |
| 7 | `#171717` | `#e5e5e5` | Primary |
| 8 | `#0a0a0a` | `#fafafa` | Foreground |

### 2.3 Website chrome vs. component library

The site chrome and the `style-nova` component library are intentionally close but not identical:

- Site chrome uses `--site-muted-foreground: #696969`; `style-nova` defaults to `#737373`.
- Site chrome buttons use `site-rounded-lg` = **8px**; `style-nova` `.cn-button` uses `--radius` = **10px**.
- Site cards/frames use **14px** (`--radius-xl: calc(var(--radius) + 4px)`); site tokens also expose `12px`/`16px`/`24px` steps for other compositions.
- ReUI Launcher uses the site chrome values for surfaces/text and the component library's radius logic for controls, rows, and keycaps.

### 2.4 Contrast

| Pair | Ratio | Result |
| --- | --- | --- |
| `#0a0a0a` on `#ffffff` | 19.8:1 | AAA |
| `#696969` on `#ffffff` | 5.49:1 | AA |
| `#737373` on `#ffffff` | 4.74:1 | AA |
| `#a1a1a1` on `#0a0a0a` | 7.66:1 | AAA |
| `#fafafa` on `#171717` | 17.18:1 | AAA |
| `#e5e5e5` on `#0a0a0a` | 15.72:1 | AAA |
| `#e40014` on `#ffffff` | 4.87:1 | AA |
| `#ff6568` on `#0a0a0a` | 6.89:1 | AA |

Body text should never fall below the `#737373`/`#a1a1a1` pair on its matching canvas. In dark mode, alpha borders (`10%` white) are preferable to gray borders because they adapt over any surface.

---

## 3. Typography

**Sans:** `Inter, "Inter Fallback", sans-serif` — used for headings, body, labels, buttons, keycaps, and navigation. (ReUI Launcher falls back to Adwaita Sans only if Inter is not installed.)
**Mono:** `ui-monospace, SFMono-Regular, "SF Mono", Menlo, Monaco, Consolas, "Liberation Mono", "Courier New", monospace` — code and diagnostics only.

| Role | Size / line-height | Weight | Tracking | Color |
| --- | --- | --- | --- | --- |
| Hero H1 (desktop) | `48px / 52.8px (1.1)` | 600 | `-0.025em` (`-1.2px`) | foreground |
| Hero H1 (small) | `24px / 1.15` → `36px / 1.1` | 600 | tight | foreground |
| Section H2 | `36px / 40px` | 700 | `-0.025em` (`-0.9px`) | foreground |
| H2 mobile | `24px / 32px` | 600 | `-0.6px` | foreground |
| Card H3 | `24px / 32px` | 600 | `-0.6px` | foreground |
| Lead / quote | `20px / 27.5px`, hero lead `18px / 29.25px (1.625)` | 500 / 400 | `-0.5px` / normal | foreground / 80% foreground |
| Section body | `16–18px / 1.625` | 400 | normal | muted-foreground |
| Base UI | `16px / 24px` | 400 | normal | foreground |
| Button / nav / control | `14px / 20px` | 500 | normal | varies |
| Compact button | `12.8px / 19.2px (0.8rem)` | 500 | normal | varies |
| Dense UI text | `13px / 19.5px` | 400–500 | normal | varies |
| Labels, badges, metadata | `12px / 16px` | 500 | normal | muted-foreground |
| Tiny metadata | `11px / 17px` | 400 | normal | muted-foreground |
| Eyebrow (uppercase) | `12px / 16px` | 500 | `~0.12em` (`1.44px`) | muted-foreground |
| Monospace code | `12–13px / 1.4–1.6` | 400 | normal | code-foreground |

**Rules:** tight tracking applies only to display sizes (`≥24px`); all uppercase eyebrows need `letter-spacing` around `1.2–1.44px`; do not use font weights below 400; avoid mixing mono into UI labels.

---

## 4. Spacing, layout, and background grid

Everything sits on a **4px base grid** (`--spacing: 0.25rem`):

| Step | Px | Common use |
| --- | --- | --- |
| 0.5 | 2 | Frame gutter padding, tab-list padding |
| 1 | 4 | Dropdown content padding, inline gap, badge accent |
| 1.5 | 6 | Kbd/item row padding, small gaps |
| 2 | 8 | Button gaps, icon-to-label, grid gutters, stack gaps |
| 2.5 | 10 | Control horizontal padding, popover padding |
| 3 | 12 | Header horizontal padding, small card padding |
| 4 | 16 | Card padding, grid cell padding, panel gaps |
| 6 | 24 | Outer container padding, large panel padding |
| 24 | 96 | Section vertical padding |

**Measured page shell:**

- Header: `56px` high (inner `55px` + `1px` hairline), container inline padding `24px` (`16px` mobile).
- Header nav items: `36px` high, `12px` horizontal padding (`10px` under `xl`), `8px` radius; icon buttons `32×32px`; header CTA `32px` high.
- Hero section: `96px` vertical padding; content column H1 max `896px`; lead copy max `576px`; announcement pill `32px` high.
- Hero CTAs: `36px` high on `≥sm` (`44px` mobile), min-width `144px`, `8px` radius.
- Showcase frame: max width `1344px` (inner panel `1338×820` in the measured capture); `2px` outer padding.
- Section headers: label + H2 + body, centered; body max `500px`; vertical section spacing `72–96px`.
- Component category grid: full-bleed `1440px` wide with six equal columns, each cell `242×80px`, collapsible `1px` borders (`-1px` overlap).

**Background grid recipe (hero/top sections only):**

```css
background-image:
  linear-gradient(to right, var(--border) 1px, transparent 1px),
  linear-gradient(to bottom, var(--border) 1px, transparent 1px);
background-size: 3px 3px;
opacity: 0.45;
height: 50vh;
mask-image: linear-gradient(to bottom, #000, transparent 50%);
```

---

## 5. Border radius

### 5.1 Scales

| Site token | Value | `style-nova` alias | Value |
| --- | --- | --- | --- |
| `--site-radius-xs` | `2px` | `--radius-xs` | `2px` |
| — | — | `--radius-sm` | `6px` (`--radius - 4px`) |
| `--site-radius-sm` | `4px` | — | — |
| `--site-radius-md` | `6px` | `--radius-md` | `8px` (`--radius - 2px`) |
| — | — | `--radius` / `--radius-lg` | `10px` (base) |
| `--site-radius-lg` | `8px` | — | — |
| `--site-radius-xl` | `12px` | — | — |
| — | — | `--radius-xl` | `14px` (`--radius + 4px`) |
| `--site-radius-2xl` | `16px` | `--radius-2xl` | `16px` |
| `--site-radius-3xl` | `24px` | `--radius-3xl` | `24px` |
| — | — | `--radius-4xl` | `32px` |
| `--site-radius-full` | `9999px` | — | — |

### 5.2 Where each radius is used

| Radius | Elements |
| --- | --- |
| `2px` | Inline code chips, tiny marks |
| `4px` | Checkboxes, micro badges |
| `6px` | Command items, menubar triggers, kbd keys, small inline buttons |
| `8px` | Site nav items, site CTA buttons, announcement arrow, tooltip, dropdown items, command dialog menus |
| `10px` | Inputs, selects, textareas, default `style-nova` buttons, dialogs, popovers, tabs lists, command input group |
| `12px` | Mid-size cards, media tiles |
| `14px` | Cards, showcase frames, command/dialog surfaces (`--radius + 4px`) |
| `16px` | Large cards / templates |
| `24px` | Large feature panels |
| `9999px` | Badges, category-count pills, announcement pill, category tab bar + active tab, switches, avatars |

`style-nova` derives most component radii from the single `10px` base: cards/dialogs are `10 + 4 = 14px`, normal items are `10 - 4 = 6px`, nested controls are `6–10px`. Change the base rather than individual components when building new surfaces.

**Measured radius frequency on the homepage:** `14px` (cards/frames), `8px` (site buttons/nav), `10px` (component controls), `6px` (command items/kbd), `4px` (checkboxes), full pills. Component-directory cells are deliberately square (`0px`) because they are a joined hairline grid.

---

## 6. Borders, elevation, focus, and motion

### 6.1 Borders and separators

- Structural hairline: `1px solid var(--border)`.
- Muted hairline at 60%: `color-mix(in oklab, var(--border) 60%, transparent)` — used on frames and grid cells.
- Dark mode `border` is `#ffffff1a`; `input` is `#ffffff26`.
- Section separators: `1px` full-width lines in `border`; vertical separators `1px × 16px` between header groups.
- Panel ring on cards/dialogs: `1px` ring at `color-mix(in oklab, var(--foreground) 10%, transparent)` (equivalent to a hairline).

### 6.2 Shadows

| Token | Value | Use |
| --- | --- | --- |
| `shadow-xs` | `0 1px 2px 0 rgb(0 0 0 / 0.05)` | Inner frame panels |
| `shadow-sm` | `0 1px 3px 0 rgb(0 0 0 / 0.1), 0 1px 2px -1px rgb(0 0 0 / 0.1)` | Announcement arrow, small lifted chips |
| Tabs active / `shadow-sm` | `0 1px 3px 0 rgb(0 0 0 / 0.1), 0 1px 2px -1px rgb(0 0 0 / 0.1)` | Segmented tab thumb |
| Popover / menu (`shadow-md`) | `0 4px 6px -1px rgb(0 0 0 / 0.1), 0 2px 4px -2px rgb(0 0 0 / 0.1)` | Dropdowns, select, popover, combobox, context menu |
| Submenu (`shadow-lg`) | `0 10px 15px -3px rgb(0 0 0 / 0.1), 0 4px 6px -4px rgb(0 0 0 / 0.1)` | Nested dropdowns |
| Frame inner highlight | `0 1px 0 rgb(0 0 0 / 0.04)` light, `0 -1px 0 rgb(255 255 255 / 0.08)` dark | 1px inset highlight inside frame panels |

No card uses a large floating drop shadow. Depth is primarily border + surface contrast.

### 6.3 Focus ring

```css
border-color: var(--ring);
outline: none;
box-shadow: 0 0 0 3px color-mix(in oklab, var(--ring) 50%, transparent);
```

- Light: border `#a1a1a1`, ring `#a1a1a1` at 50%.
- Dark: border `#737373`, ring `#737373` at 50%.
- Invalid fields switch border/ring to `--destructive` at 20–40%.
- Buttons and inputs share the same `3px` ring.

### 6.4 Interaction states

| Role | Default | Hover | Pressed |
| --- | --- | --- | --- |
| Primary button | bg `primary`, text `primary-foreground` | `primary` at 80% opacity | `translateY(1px)` |
| Outline button | bg `background`, border `border` (dark: `input` at 30%) | bg `muted` (dark: `input` at 50%) | `translateY(1px)` |
| Secondary button | bg `secondary` | mix `secondary` + `foreground` 5% | `translateY(1px)` |
| Ghost button / nav | transparent | bg `muted` (dark: `muted` at 50–60%) | `translateY(1px)` |
| Destructive | bg `destructive` at 10%, text `destructive` | bg at 20% | `translateY(1px)` |
| Dropdown item focus | transparent | bg `accent`, text `accent-foreground` | — |
| Command item selected | bg `muted`, text `foreground` | same | — |
| Table/grid cell | bg `background` | bg `muted` at 45% | — |

Disabled controls use `opacity: 0.5` and `pointer-events: none`. Invalid controls use `destructive` border and ring.

### 6.5 Motion

- Transition duration: `150ms` (Tailwind default). Some marketing surfaces use `200ms`.
- Easing: `cubic-bezier(0.4, 0, 0.2, 1)`.
- Animated properties: color, background-color, border-color, outline-color, text-decoration-color, fill, stroke, box-shadow.
- Popover/dialog/dropdown enter: `opacity 0 → 1`, `scale 0.95 → 1`, translate `8px → 0` (per side), `100–150ms`; exit reverses.
- Accordion opens with `height` transition; active tab thumb uses shadow, not sliding spring animation.
- Do not animate layout on keystroke paths in the launcher.

---

## 7. Component specifications

### 7.1 Header and navigation

- Sticky bar, `56px` tall, `background`, bottom hairline, `container` padding `24px`.
- Logo at left (`84px` wide on desktop, `68px` mobile), nav starts `24px` after brand.
- Nav item: `36px` height, `8px` radius, `14px/20px` weight 500, padding `8px 12px`; hover/expanded background `accent` (`#f5f5f5`); dark hover `muted/60`; chevron `14px`, rotates `180°` over `200ms` when expanded.
- Right cluster: gap `2px` between icon items; search/theme icons `32×32px`, `8px` radius, `16px` icon, ghost hover `muted`; vertical separator; social links `32px` high; `Sign in` ghost button `32px` high, padding `0 12px`; `Get All-Access` primary `32px` high, padding `0 12px`, radius `8px`, font `12.8px/500`.

### 7.2 Buttons

| Property | Site chrome button (`site-rounded-lg`) | `style-nova` `.cn-button` |
| --- | --- | --- |
| Radius | `8px` | `10px` default; `8px` for `sm`/`xs` (`min(radius-md, 12px)` / `min(radius-md, 10px)`) |
| Font | `14px/20px`, 500 | `14px/20px`, 500 (xs: 12px) |
| Heights | header `32px`, hero `36px` (`44px` mobile) | xs `24px`, sm `28px`, default `32px`, lg `36px` |
| Horizontal padding | `10–12px` | `10px` default; `8px` with leading icon, `8px` with trailing icon |
| Gap | `6px` hero, `4px` header | `4px` xs/sm, `6px` default/lg |
| Icon size | `16px` | `14px` sm/size, `16px` default/lg |
| Variants | primary, outline, ghost | default, outline, secondary, ghost, destructive, link |
| Press | translate down `1px` | translate down `1px` |
| Focus | border ring + 3px 50% ring | border ring + 3px 50% ring |

Icon-only variants: `24px` (icon-xs), `28px` (icon-sm), `32px` (default), `36px` (lg), with the same radius ladder.

### 7.3 Badges, count pills, and chips

- Height `20px`, padding `2px 8px`, `12px/16px` weight 500, pill radius (`9999px`).
- Outlined count variant: `background`/transparent fill, `1px solid border` (`60%` opacity on grid cells), text `muted-foreground`.
- Secondary variant: bg `secondary`, text `secondary-foreground`.
- Destructive variant: bg `destructive` at 10%, text `destructive`; dark: bg `destructive` at 20%.
- Site category grid count pills measured `22px` high with `2px 8px` padding, bg `muted/45`, border `border/60`, radius full.

### 7.4 Keycaps (`kbd`)

- Height `20px`, min-width `20px`, padding `0 4px`, radius `6px` (`radius - 4px`).
- Background `muted`, text `muted-foreground`, font **sans** `12px/16px` weight 500.
- No border in `style-nova`; no shadow. In the launcher, lifted keycaps inside a selected row invert to `background` + `1px border` + foreground text so they stand out on the `muted` selection fill.

### 7.5 Inputs and command palette (`style-nova`)

**Input** (`.cn-input`): height `32px`, radius `10px`, border `1px solid input`, padding `4px 10px`, text `16px/24px` (use `14px` in compact chrome), background `background`, transition `150ms`; focus-visible border `ring` + `3px` ring at 50%; disabled bg `input/50`.

**Command input group** (`.cn-command-input-group`): height `32px`, radius `10px`, border `input` at 30%, muted input fill, no shadow; wrapper padding `4px 4px 0`.

**Command container**: radius `14px`, padding `4px`.

**Command group**: padding `4px`; heading padding `6px 8px`, `12px/16px` weight 500, `muted-foreground`.

**Command item**: display flex, align center, gap `8px`, radius `6px`, padding `6px 8px`, `14px/20px`; selected `background: muted`, `color: foreground`; icons `16px`; no border; no outline.

**Command list**: max height `288px` (`72 × 4px`), scroll padding `4px`, hidden scrollbars.

**Command dialog**: radius `14px`; overlay uses `backdrop-filter: blur(var(--blur-xs))`; enter/exit opacity + scale `0.95`.

In the launcher the same pattern is expressed as a `36px` search shell inside the `56px` header: `1px border`, `10px` radius, focused border `ring` + 3px outer ring at 50%, muted `16px` icon, `14px` input, `24px` clear button, `28px` outline `^K` chip, and `28×28px` ghost settings button.

### 7.6 Cards, frames, and panels

**`style-nova` card**: radius `14px`, padding `16px` (`12px` small), gap `16px`, background `card`, `1px` ring at `foreground 10%`, text `14px/20px`.

**Marketing frame** (double hairline):

```text
outer:  radius 14px · padding 2px · background #f5f5f5 · border 1px #e5e5e5/60
inner:  radius 14px · background #ffffff · border 1px #e5e5e5
        shadow-xs 0 1px 2px rgb(0 0 0 / .05)
        inset highlight 0 1px 0 rgb(0 0 0 / .04)  (dark: 0 -1px 0 rgb(255 255 255 / .08))
```

**Panel**: padding `24px`, gap `24px` (`16px` compact), radius `14px`. Dark frame outer shell uses `background/20` and `border/60`; inner panel is `#0a0a0a` with `10% white` border.

**Launcher equivalent (680×520):** outer `14px` radius shell in `#f5f5f5` (`#161616` dark), `1px` border, `2px` gutter; inner `14px` radius panel in `#ffffff` (`#0a0a0a` dark), `1px` border; content inset `3px` total.

### 7.7 Tabs and category pill bar

- Segmented list: height `32px`, radius `10px`, padding `3px`, bg `muted`; trigger radius `8px`, padding `2px 6px`, `14px/20px` weight 500; active trigger gets `background`, `foreground`, and tab shadow `0 1px 3px rgb(0 0 0 / .1), 0 1px 2px -1px rgb(0 0 0 / .1)`.
- Marketing category bar: full pill (`9999px`), height `42px`, bg `muted/60`, border `border/60`, padding `2px`, gap `4px`; active pill is `primary` fill with `primary-foreground` text; inactive items are `muted-foreground` and hover to foreground.
- Tabs line variant removes radius, background, and shadow; active indicator is a full-width `2px` line in `foreground`.

### 7.8 Popover, dropdown, dialog, tooltip

| Surface | Radius | Padding | Border / ring | Shadow |
| --- | --- | --- | --- | --- |
| Popover | `10px` | `10px` | ring `foreground/10%` | popover |
| Dropdown / select / combobox / context menu | `10px` | `4px` | ring `foreground/10%` + border | popover |
| Submenu | `10px` | `4px` | ring `foreground/10%` | submenu |
| Dialog / alert dialog | `14px` | `16px` | ring `foreground/10%` | popover-like |
| Tooltip | `8px` | `6px 12px` | none | small; `12px/16px`, `primary` inverted surface |

Dropdown/select items: radius `8px`, padding `4px 6px`, gap `6px`, `14px/20px`; highlighted item fills `accent` (`#f5f5f5` / `#404040`). Menus have min-width `128px` (dropdown) or `144px` (select).

### 7.9 Switch, checkbox, toggle

- Switch: `32×18.4px`, pill radius, checked track `primary`, unchecked track `muted`; thumb `16px` circle, `background` (dark checked: `primary-foreground`; dark unchecked: `foreground`); small variant `24×14px` with `12px` thumb. Focus ring 3px.
- Checkbox: `16×16px`, radius `4px`, border `input`; checked fill `primary` with `primary-foreground` check.
- Toggle button: flush with default button radius `10px`, `14px/20px` weight 500, icon `16px`, `36px` height default / `28px` small.

### 7.10 Grid cells and directory lists

- Joined hairline grid: `background` cells, `1px solid border/60`, negative `1px` margins, cell min-height `80px`, padding `16px 20px 16px 16px`.
- Layout: `16px` leading icon, label (`14–16px` medium/regular), trailing outlined count pill with `margin-left: auto`.
- Hover: cell background `muted/45`; no border change; focus ring uses `site-ring`.
- Missing/disabled rows stay in the grid at reduced opacity; avoid removing cells from the matrix.

### 7.11 Empty state

- Icon tile `32–40px`, radius `10px`, background `muted`, icon `16–20px` in foreground.
- Title `14px/20px` weight 500–600, foreground; description `12–14px` muted-foreground; centered stack with `16px` gap inside a dashed `border` container or open canvas.

### 7.12 Icons

- Lucide outline icons, `24×24` viewBox, stroke `2`, round caps/joins, `currentColor`.
- `16px` (`size-4`) inline with text and inside default buttons/inputs; `14px` (`size-3.5`) inside small buttons, chevrons, and compact metadata; `12px` for tiny badges.
- Icons inherit text color; only charts, status dots, and destructive states are colored. Do not mix filled and outline icon families in the same row.

### 7.13 Section-header pattern

```text
centered column, gap 8–12px
  eyebrow:    12px / 16px · 500 · uppercase · tracking ~1.44px · muted-foreground
  heading:    36px / 40px · 700 · tracking -0.9px · foreground · text-wrap balance
  description: 16–18px / 1.625 · 400 · muted-foreground · max-width 500px
  actions:    8px gap, primary + outline buttons
```

---

## 8. Applied to TinySpot

### 8.1 Built-in themes

`src/theme.{h,cpp}` exposes the ReUI Light and ReUI Dark palettes as the default **TinySpot Light** and **TinySpot Dark** variants of `themeId: "tinyspot"` (`appearanceMode` `light` / `dark`), alongside Follow Omarchy / Graphite Dark / Paper Light; **T3 Code Dark** (`t3-dark`) is a separate first-class dark theme documented in [T3-UI-CHECKLIST.md](T3-UI-CHECKLIST.md). The standalone **ReUI Light** / **ReUI Dark** picker entries were removed; saved `reui` and `reui-dark` ids migrate to TinySpot Light/Dark.

| UI label | Theme id | Mode | Canvas | Primary | Border | Frame |
| --- | --- | --- | --- | --- | --- | --- |
| TinySpot Light (ReUI Light) | `tinyspot` | Light | `#ffffff` | `#171717` | `#e5e5e5` | `#f5f5f5` |
| TinySpot Dark (ReUI Dark) | `tinyspot` | Dark | `#0a0a0a` | `#e5e5e5` | `#ffffff1a` | `#161616` |
| T3 Code Dark | `t3-dark` | Dark | `#0a0a0a` | `#346bf1` | `#191919` | `#000000` |

These ids are accepted by `SettingsStore` validation and appear in **Settings → Appearance → Theme**. Every theme renders through the same T3 Code layout/geometry profile in QML and resolves its complete semantic `ui*` palette in `src/theme.cpp`; legacy `Theme::reui()` / `Theme::t3()` flags remain for diagnostics. All palettes then pass through `applyGlassTokens()` (`src/theme.cpp`) and the frosted/solid surface resolver; base RGB values in the tables below are unchanged.

### 8.2 Launcher theme token mapping

| Theme property | ReUI Light | ReUI Dark | Launcher use |
| --- | --- | --- | --- |
| `background` | `#ffffff` | `#0a0a0a` | Inner panel, inputs, search shell |
| `backgroundBottom` | `#ffffff` | `#0a0a0a` | Flat canvas (no legacy gradient) |
| `frame` | `#f5f5f5` | `#161616` | Outer frame gutter |
| `ring` | `#a1a1a1` | `#737373` | Focus ring (3px at 50%) + focused input border |
| `surface` | `#ffffff` | `#171717` | Settings cards, emoji preview tile |
| `surfaceElevated` | `#ffffff` | `#262626` | Legacy light surfaces |
| `keycap` | `#f5f5f5` | `#262626` | Kbd background, inactive chips, empty icon tile |
| `keycapBorder` | transparent | transparent | Keycaps have no border in ReUI |
| `pill` | `#f5f5f5` | `#262626` | Ghost hover, lifted surfaces |
| `pillBorder` | `#e5e5e5` | `#ffffff1a` | Hover outline |
| `foreground` | `#0a0a0a` | `#fafafa` | Body text |
| `foregroundBright` | `#0a0a0a` | `#fafafa` | Titles and active states |
| `muted` | `#696969` | `#a1a1a1` | Secondary copy, footer labels, section headers |
| `dim` | `#737373` | `#8a8a8a` | Placeholder, tertiary metadata |
| `selection` | `#f5f5f5` | `#262626` | Selected command row, active nav item |
| `selectionHover` | `#fafafa` | `#161616` | Row/nav hover (`muted` at ~45%) |
| `border` | `#e5e5e5` | `#ffffff1a` | Card/search/row/selection borders |
| `borderSubtle` | `#e5e5e5` | `#ffffff12` | Hairline separators |
| `accent` | `#171717` | `#e5e5e5` | Primary action pill, active chips, toggle checked |
| `accentForeground` | `#fafafa` | `#171717` | Text on primary |
| `accentSoft` / `accentBorder` | `#f5f5f5` / `#e5e5e5` | `#262626` / `#ffffff26` | Soft accent fills/borders |
| `warning` / `-Soft` / `-Border` | `#a16207` / `#fefce8` / `#fde68a` | `#facc15` / `#2a2308` / `#5c4a0b` | Status banner |
| `danger` | `#e40014` | `#ff6568` | Destructive semantics |
| `muted icons` (blue/cyan/green/magenta/yellow) | `#696969` | `#a1a1a1` | Quiet monochrome chrome |

### 8.3 Radius and geometry rules in the launcher

| Launcher property | ReUI value | Equivalent site token |
| --- | --- | --- |
| `cardRadius` | Effective `Theme::radius` (Hyprland `decoration:rounding` in Auto; override `0–16`) | card/frame radius token |
| `controlRadius` | `10px` | input / command input group / dialog `10px` |
| `buttonRadius` | `8px` | site CTA, chips, verb pill, theme tiles, icon buttons |
| `rowRadius` | `6px` | command item / kbd / nav item |
| `keyRadius` | `6px` | `kbd` `6px` |
| `pillRadius` | `8px` for action controls; full rounded on switches/chips | site buttons `8px`; pills `9999px` |

- Header: `56px`, `36px` search shell inset `10px`, `1px` hairline below.
- Result rows: `36px` (`32px` compact), inset `8px` horizontally, selected fill `selection` with **no border**, icon `18px`, title `13px`, detail `12px` muted, chevron `13px`.
- Selected-row action pill: `24px` high, `8px` radius, accent fill, accent-foreground text, `12px` medium.
- Footer: `40px` high, `20px` keycaps (`6px` radius, sans `11px` medium, no border), labels `12px` muted.
- Actions panel rows: `36px`, same row treatment; selected row keycap lifts to `background` + `1px border`.
- Empty state: `40px` icon tile, `10px` radius, muted fill, centered title + description.
- Settings: `56px` header, `160px` sidebar, `36px` nav rows (`6px` radius, no selected border), cards `10px` radius, inputs `32px` high (`10px` radius, background fill, focus ring border), theme tiles `40px` high (`8px` radius), switches `32×18px`, chips `28px` high (`8px` radius), shortcut rows `40px`.

### 8.4 What changed in the implementation

> Historical note: these bullets record the original ReUI rollout (`fdedf9b`). Commit `aa6d193` later unified every palette onto the T3 Code layout/geometry profile and shared frosted-glass tokens; ReUI Light/Dark later became the TinySpot Light/Dark variants (`tinyspot` + `appearanceMode`) and the standalone `reui` / `reui-dark` picker entries were removed, with saved ids migrating automatically.

- `src/theme.{h,cpp}` — new `reui` / `reui-dark` built-in palettes, explicit tokens, `reui` / `frame` / `ring` properties, exact sRGB values instead of derived graphite formulas.
- `src/settings_store.{h,cpp}` — validation allowlist accepts `reui` and `reui-dark`.
- `src/Main.qml` — ReUI profile: double-hairline frame, command search shell + 3px focus ring, 36px rows, filled primary action pill, borderless row selection, ReUI keycaps, 40px footer, emptied-state icon tile, ReUI typography/spacing in actions/emoji/footer.
- `src/SettingsView.qml` — ReUI profile for header, sidebar, cards, inputs, chips, switches, theme picker, shortcut rows, and diagnostics.
- `src/main.cpp` — look-screenshot dev hooks gained `OMARCHY_LOOK_THEME=<id>` and `OMARCHY_LOOK_SETTINGS=1 OMARCHY_LOOK_TAB=<n>` for reproducible offscreen captures.
- `tests/bookmarks_settings_tests.cpp` — theme count, ReUI Light/Dark token assertions, and settings round-trip coverage.

### 8.5 Preview captures (offscreen software renderer, 680×520)

Light main (sample dataset):

![ReUI Light launcher main view](assets/reui/reui-light-main.png)

Light actions panel (`Ctrl+K`):

![ReUI Light actions panel](assets/reui/reui-light-actions.png)

Light Settings → Bookmarks:

![ReUI Light settings](assets/reui/reui-light-settings.png)

Light Settings → Appearance (ReUI Light selected):

![ReUI Light appearance](assets/reui/reui-light-appearance.png)

Light empty state (`zzzzzz`):

![ReUI Light empty state](assets/reui/reui-light-empty.png)

Dark main:

![ReUI Dark launcher main view](assets/reui/reui-dark-main.png)

Reproduce any capture:

```bash
# Light main
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
  OMARCHY_LOOK_THEME=tinyspot OMARCHY_LOOK_APPEARANCE=light OMARCHY_LOOK_SCREENSHOT=/tmp/reui-light.png \
  ./build/tinyspot --sample serve

# Dark, Appearance tab
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
  OMARCHY_LOOK_THEME=tinyspot OMARCHY_LOOK_APPEARANCE=dark OMARCHY_LOOK_SETTINGS=1 OMARCHY_LOOK_TAB=1 \
  OMARCHY_LOOK_SCREENSHOT=/tmp/reui-dark-appearance.png \
  ./build/tinyspot --sample serve
```

### 8.6 Using the theme

Open the launcher, press `Ctrl+,`, go to **Appearance**, and select **TinySpot** with **Light** or **Dark** (or set `"themeId": "tinyspot"` with `"appearanceMode": "light"` / `"dark"` in `~/.config/tinyspot/settings.json`). TinySpot Dark/Light use the ReUI Dark/Light palettes; saved legacy `reui` / `reui-dark` ids migrate automatically. Every theme shares the same layout/geometry while resolving its own complete semantic palette (`ui*` tokens), contrast-corrected for both **Frosted Glass** (theme-tinted compositor blur) and **Solid** surface modes. Auto corner radius follows the effective `Theme::radius` (Hyprland `decoration:rounding`); choosing `0/4/8/12/16` overrides the card radius and derives the inner radii from it.

---

## 9. Implementation checklist for future ReUI screens

- [ ] Canvas/panel is `background`; structural lines are `1px border` (10% white in dark).
- [ ] Outer frame uses muted gutter + `2px` padding when using the double-hairline style.
- [ ] Cards/frames use `14px` radius; controls `10px`; buttons `8px`; rows/kbd `6px`; only badges/tabs/switches are full pills.
- [ ] Filled primary is `#171717` light / `#e5e5e5` dark; hover at 80%; press moves content down `1px`.
- [ ] Every focusable element shows the `ring` border + `3px` ring at 50% (never remove outlines).
- [ ] Text follows the Inter ramp: 14/20 medium controls, 12/16 medium labels, 36/40 bold section headings, `-0.025em` tracking only on display sizes.
- [ ] Spacing is multiples of 4px; 32px header controls, 56px header, 16–24px panel padding.
- [ ] Empty states use a muted `40px` tile with `10px` radius; no harsh empty illustrations.
- [ ] Shadows stay at `shadow-xs` for panels; popovers only use `0 4px 6px / 0 2px 4px` at 10%.
- [ ] Colored hues are restricted to semantic status, charts, destructive states, and brand marks.
- [ ] Dark mode relies on alpha borders (`#ffffff1a`, `#ffffff26`) and surface steps (`#0a0a0a → #171717 → #262626 → #404040`).

For interaction, focus, and accessibility checks derived from T3 Code's UI principles, see [T3 UI checklist](T3-UI-CHECKLIST.md).
