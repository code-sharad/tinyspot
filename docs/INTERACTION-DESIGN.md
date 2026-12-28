# TinySpot interaction design

These rules apply to the palette, every search provider, popovers, Settings, tray and future surfaces. They describe how interactions should work. Use [Tinycast UI](TINYCAST-UI.md) for appearance, [Features](FEATURES.md) for the shortcut and mode inventory, [Architecture](ARCHITECTURE.md) for data boundaries and [Performance](PERFORMANCE.md) for measurement.

**The user can always keep typing, change selection or cancel.** If a feature competes with those actions, defer its work, simplify its presentation or omit the enhancement.

## Before adding an interaction

Describe the path in the change or test. What opens it? Where does typing go? Which item will Enter act on? What does Escape preserve? What happens if the result arrives late, fails or disappears? Reuse an existing interaction when the answers match. Check shortcuts against the active field, mode, popover and desktop bindings.

## Focus and navigation

| Context | Required behavior |
| --- | --- |
| Open or toggle | Alt+Space and tray activation control one palette. Leave Super+Space untouched. Accept the first keystroke immediately. Respect the query-on-open setting and privacy clearing rules. |
| Search | Keep the caret in search while moving selection. Up/Down, Ctrl+P/N and Shift+Tab/Tab move through results. Keep the selected row visible with minimal scrolling. Preserve normal text editing, paste, key repeat and input method composition. |
| Search mode | Require the configured prefix followed by a space. Show the active mode separately from editable text. Backspace on an empty mode field returns to global search. |
| Emoji grid | Shows all emojis grouped under clean inline category headers (with Frequently used first when present); searching keeps matches grouped by category. Left/Right move one cell at the query edges and keep caret editing inside the query otherwise. Up/Down move one visual row across sections, clamping to shorter rows. Scrolling updates the active category pill; Alt+Down opens the category picker with focus in its search field, and choosing a category clears any search and scrolls to that section. Hover can show a label immediately in the footer, and holding the pointer over an emoji tile for `500 ms` shows a compact opaque tooltip pill with its label (flipping below near the header and clamping inside the panel); moving away, scrolling, typing, clicking, keyboard navigation, or opening a menu cancels it immediately. |
| Actions | Ctrl+K swaps the header into an Actions bar (back button, selected-item context chip, action filter input and Esc keycap) with an opaque full-width drop sheet anchored directly beneath it over a tinted dim scrim. Shows grouped `Primary`/`Manage` sections with two-line rows (icon, title, detail subtitle and filled shortcut chips) plus a compact keyboard hint strip. Desktop applications expose parsed `[Desktop Action ...]` items alongside Copy Desktop Entry Path, Copy Exec Command and Reveal in File Manager. Keep the action filter separate from the main query; closing returns to search with the original item selected if still available. |
| Options and categories | Options exposes Settings and search modes. The emoji category menu filters categories. Only one popover owns input at a time. Closing or switching clears obsolete filters. |
| Settings | Ctrl+, toggles Settings. Move focus into Settings and return it to search on close. Support keyboard traversal and visible focus. One activation changes a switch once. Explain invalid values near the field and report save failures. Appearance applies theme, Light/Dark/System variant and Frosted Glass/Solid surface changes immediately, previews each theme with its resolved palette, disables variant controls for single-appearance themes, and keeps Reset appearance independent of Reset defaults. |
| Dismiss or launch | Release the keyboard grab promptly. On cancellation restore the prior window when enabled. After launching or switching, let the destination take focus. Hidden views and delayed callbacks must never reclaim it. |
| Welcome Guide | A fresh install opens the three-step Welcome Guide (`680×480`) on the first user-initiated open from any entry point (`Alt+Space`, app launcher, tray, `tinyspot open`, `show`, `settings`), never on `--start-hidden` autostart. Existing settings files without `hasCompletedOnboarding` are treated as completed. `tinyspot onboarding` and Settings → General → Welcome Guide → **Show Again** replay it; closing a replay returns to Settings. Enter advances one step (auto-repeat ignored), Back is hidden on step 1, and Escape cancels shortcut recording before dismissing. Completing or dismissing persists `hasCompletedOnboarding = true`; resetting settings preserves it. Every step is optional and never blocks progress. Reduced motion disables entrance, slide, stagger, keycap and preview animations, and animations never delay input. |

### Escape unwinds one step per press

Handle the innermost applicable step and consume the event. Never let the same press reach the surface underneath.

1. Let an active editor or confirmation cancel its local operation. At the Settings screen level, clear a nonempty sidebar or theme search query first; otherwise close Settings and return to search.
2. In Actions, Options or emoji categories, clear a nonempty filter first. With an empty filter, close the popover.
3. In a search mode, clear the search terms while keeping the mode. From an empty mode, return to global search.
4. In global search, clear a nonempty query. From empty search, dismiss.

Example with the default file prefix and file search enabled: `f report` → Ctrl+K → type `copy`. Successive Escape presses clear `copy`, close Actions, clear `report`, leave file mode, then dismiss. Test through the QML window because a direct backend dismissal skips the field and menu handlers.

### Welcome Guide steps

- **Welcome:** the logo/glow entrance and staggered feature tiles are decorative; Enter works immediately while they animate.
- **Make It Yours:** toggling any feature switches the primary label from **Skip** to **Continue**; both advance and changes save through the normal settings path. Clipboard and Google search stay off until explicitly enabled.
- **Try Your Shortcut:** pressing the configured shortcut (delivered by Hyprland over IPC) keeps onboarding visible, highlights the keycaps and shows the launcher preview confirmation; it never hides the guide. Clicking the keycaps enters recording; a modifier plus key is required, `Super+Space` and conflicts with other Hyprland bindings are refused with a visible reason, and only TinySpot's own `bindings.lua` line is rewritten (reloaded and verified with rollback on failure). The launch-at-login switch (also available in Settings → General → **Startup**) reflects and edits TinySpot's `autostart.lua` line when present; disabling keeps an opt-out marker that future installer runs respect. When `autostart.lua` is absent, TinySpot falls back to an owner-only `$XDG_CONFIG_HOME/autostart/tinyspot.desktop` entry (`serve --start-hidden`), removed idempotently when disabled. Write failures display inline without changing the checked state. Get Started or close completes the guide and returns to the launcher (or Settings for a replay). Compositor-grabbed shortcuts cannot be captured while recording; choose an unbound combination.

## Selection, pointer and actions

- Keep keyboard selection distinct from hover and input focus. Keyboard navigation and list scrolling clear row hover until the pointer moves within the list again. At the start or end of the results, the corresponding viewport edge stays clear. Where more content continues, fade the pixels near that edge equally for all results, including selected rows and emoji cells. Keep both edges clear when everything fits. Scrolling only changes the viewport. Scrollbar thumbs support direct dragging (down scrolls down, up scrolls up) and track-click jumping without leaking events to the underlying `Flickable`, and all scrollable views scale touchpad `pixelDelta` (`2.5×` to offset Hyprland's default `0.4` touchpad `scroll_factor`, restoring `1.0×` effective speed). A click acts on the clicked target. A popover or footer click must never activate a row behind it.
- Drag a file or folder result from global or dedicated file search with the left mouse button. Crossing the desktop drag threshold offers that one local URL for copying. Immediately let pointer input pass through to the app underneath. Fade out the entire panel over 80 ms (instantly with reduced motion) while keeping its source surface mapped. Only the file badge follows the pointer. An accepted drop dismisses the launcher. A rejected or cancelled drag restores the panel, query, keyboard selection and pointer input. A missing item reports an error. Never open an item on drag release or substitute a new result at the pressed index. Click and Enter still open the item, and Actions offers Copy full path.
- Preserve a manual selection by stable identity across updates to the same query. Discard stale replies. If the target vanishes, invalidate its actions, explain what changed and require a fresh choice before executing a replacement.
- Show a recognizable title and a distinguishing detail for duplicates, such as a parent directory or branch. Make the primary action predictable. Enter, click and accessible activation on the same target must agree. Keep secondary actions in Actions.
- Require explicit confirmation for destructive power actions. Name the consequence and offer cancellation. Holding Enter must never confirm the next step automatically.
- Give controls accessible names, roles and state. Provide keyboard access to pointer actions. Keep selection, focus and disabled states distinguishable without relying on hue or hover alone. Hiding the footer must leave keyboard commands available.
- Theme tiles are radio buttons with miniature previews using the same resolved tokens as the launcher: Tab focuses, Space/Enter/click selects, the selected tile shows a check badge and accent border, and **Apply to desktop** remains a separate explicit action for Omarchy themes. Search filters Omarchy themes live; Escape clears the query before closing Settings. Reset appearance restores theme, appearance variant, surface mode, radius and display options without touching bookmarks, search sources or behavior settings.

## Feedback and layout

| State | What the user should see or be able to do |
| --- | --- |
| Waiting | Keep local results usable. Reserve space for delayed content only where needed. Avoid flashing a spinner on quick responses. |
| Empty | Distinguish an empty source from no matches. Offer a useful next step, such as changing the query or adding a search folder. |
| Disabled or unavailable | Explain whether the source needs opt-in or cannot be reached. Keep unrelated sources usable. Never silently enable a provider. |
| Failed | Say what failed and how to recover. Preserve editable input. Never report a successful copy, launch or save after a known failure. |
| Completed | Give brief feedback for actions that stay in the launcher. Let an opened destination provide its own feedback. |

Keep the search header and optional footer fixed while results scroll. With icons enabled, align result titles with the search text. Place details directly after each title and keep kind labels aligned at the right edge. Keep controls under the pointer stable as content arrives. Elide secondary details before hiding the action or selection. Check long names, small displays, scaling and both theme appearances. Motion must be interruptible and must never delay input, execution or dismissal. Avoid continuous animation.

## Background work and privacy

- Keep I/O, decoding and network waits off the input and rendering paths. Bound work and memory. Cancel obsolete requests and check the active query, target and visibility again before publishing results.
- Keep local search local. Send queries only within an explicitly enabled online mode. Never log private content. Clear sensitive state on hide, dismissal, lock or disable, including pending replies. A late reply must never repopulate a hidden surface.
- Compare warm open, typing and hidden memory before and after relevant changes using the same workload and backend. Measure optional content separately. Report regressions even inside budget. Label frameSwapped as a proxy.

### File and clipboard previews

Previews are available only in dedicated file search (`f `) and dedicated clipboard search (`cb `). Normal application search, global search that includes file results, narrow displays, Settings, and preview-disabled mode keep the compact `750×475` launcher. On space-permitting displays (at least `1024` logical pixels wide) a dedicated file or clipboard screen with previews enabled expands to `1000×475`: results stay on the left (`660px`) and a stable `340px` preview column appears on the right. `Ctrl+Shift+P` or the header **Preview** control toggles previews for both modes and persists the setting; turning previews off immediately returns to the compact launcher.

Dedicated search modes use their space cleanly: the search header omits the mode chip (the back chevron and mode placeholder establish the screen), dedicated-mode result rows omit redundant trailing kind labels (`File`, `Clipboard`, `Bookmark`, `Search`), and the preview card floats beside the results without a permanent vertical divider rule. The preview pane width is resizable (`240–520px`) by dragging its vertical boundary; the handle is invisible at rest and shows a subtle 2px cue only on hover or while dragging. Type icons carry file and clipboard identity, so rows show names, parent paths and clipboard `#N` indexes without `folder ·`, `image ·` or `N chars ·` descriptors; disabling `Show icons` restores those descriptors, and accessible descriptions always include the type. Detailed preview labels such as `Folder`, `PDF document` and `Clipboard image` stay in the preview card.

Moving selection is the refresh point. Immediately replace the previous pane content with the new filename/entry, type, source line, and icon/metadata placeholder; never leave the previous item's image or text visible while another item is selected. Keep typing focus in search. Once selection settles for `70 ms`, one bounded worker loads that selection only; cached selections display immediately. Ordinary local images and text should reach the pane within `150 ms` p95, with cached selections under `16 ms`. Do not add spinners, flicker, or layout shifts; a preview that takes too long may wait, while the launcher and Enter never wait for it.

File search V1 previews: PNG/JPEG/WebP/GIF first-frame thumbnails (maximum `384×384`), plain-text/source/Markdown excerpts (read at most `16 KiB`, rendered excerpt capped for responsiveness), folders (icon and path), and unsupported files (icon, type, size/modified metadata, and a short explanation). A missing file explains that it is unavailable. Clipboard search previews show the selected clipboard image using the same bounded thumbnail cache and decoder limits (with type/dimensions/size and clipboard entry context), or a bounded multi-line excerpt for clipboard text (already in memory; no disk read or temp file). Disabled file or clipboard search keeps the compact launcher and shows its existing off row with Settings access; never expand preview for a disabled source. Keep list rows lightweight; never decode thumbnails for unselected clipboard rows. Preview failures never disable Copy, Paste, Open, reveal, or dismissal. `Escape` keeps its existing order; leaving file or clipboard mode, hiding, dismissing, locking, or disabling previews clears the visible preview and pending work. Clipboard preview cache/state clears with clipboard memory, the cache is memory-only, and there is no filesystem watcher. For V1.1 PDF/video support, investigate reusing existing Linux desktop thumbnails before adding more decoders.

## Verification for changed paths

- Exercise the happy path with keyboard alone, then pointer and mixed input. Check the first keystroke, Enter target, each Escape step and final focus destination.
- Test rapid typing, held navigation, a stationary pointer, late updates, missing targets, empty results and failure where applicable. Hide and reopen while work is pending.
- Cover changed transitions in offscreen tests. Assert the focused field, selected identity and action outcome. For panel input, focus or visibility changes run the [live Hyprland checklist](HYPRLAND-CHECKLIST.md). Follow the [repository gates](../AGENTS.md) and record unverified cases.
