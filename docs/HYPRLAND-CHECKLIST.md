# Live Hyprland checklist

[Repository instructions](../AGENTS.md) · [Performance method](PERFORMANCE.md) · [Interaction design](INTERACTION-DESIGN.md)

## Setup

From the project root, build the launcher and start an isolated software-mode instance. The sample dataset makes results predictable and simulates app actions.

```bash
./bin/build
test_dir=$(mktemp -d "${XDG_RUNTIME_DIR:?}/launcher-check.XXXXXX")
launcher=./build/tinyspot
"$launcher" serve --sample --backend software --start-hidden --socket "$test_dir/control.sock" &
launcher_pid=$!
```

Wait for the daemon’s `ready` line. In a scratch terminal or editor window, use the command below to open the panel during the checks. Run it from a terminal when testing focus restoration to that terminal. To test another window, invoke it from a test binding or schedule it briefly and focus that window before the panel opens. Use the same socket for each IPC command.

```bash
"$launcher" toggle --socket "$test_dir/control.sock"
```

## Checks

| Check | Steps and pass criteria |
| --- | --- |
| First keystroke and repeat | Open and immediately type `atl`. The field reads exactly `atl` and both Atlas worktrees appear. Hold Backspace until empty. The field clears and remains empty after release. Paste `atl` and confirm the same results. |
| Drawer and shortcuts | Search `chrome` and press Ctrl+K. Type `inc` and confirm it filters the actions. Press Alt+I. The drawer closes and the footer reports **Open incognito window · Google Chrome**. Repeat with Enter on the highlighted action and verify the same outcome. |
| Navigation and cancellation | Search `atl`. Move the selection with Up and Down. Open the drawer with Ctrl+K, then press Escape once. The drawer closes and the query and selected row remain. Press Escape again to clear `atl` while keeping search focused. Press Escape a third time. The panel disappears and the previously focused window immediately accepts typing. |
| Result edges and hover | With enough results to scroll, leave the pointer over a result and hold Down, then Up, through the list boundaries. Check that only the keyboard selection follows the keys, the first and last rows are clear at their respective ends, and the selected row fades gradually as it passes through either active edge. Move the pointer again and confirm hover returns without changing selection. Repeat in a dedicated search mode. |
| Repeated use | Repeat open, immediate `atl`, Escape to clear, Escape to dismiss, then type a character in the scratch window. Record the cycle count. Pass with zero missing or extra characters and zero stuck keyboard grabs. Use 100 cycles for the roadmap’s full desktop regression check. |
| Desktop transitions | Repeat the focus check over a fullscreen window. Lock while the panel is open and verify typing goes to the lock screen; on lock the clipboard/Google caches and query clear and the panel dismisses. After unlock, verify the desktop receives input. On a mixed-scale setup, repeat on each monitor and after disconnecting the monitor hosting the panel. The next open must be usable on a connected display. |
| Tray integration | Click the top-bar tray icon to toggle the panel; open the right-click menu and verify **Open/Hide Launcher**, **Settings**, **Refresh Index**, **Restart**, and **Quit**. Left-click must not duplicate the palette. |
| Welcome Guide | With a fresh settings file (no `hasCompletedOnboarding`), verify the first `Alt+Space`/desktop-icon/`tinyspot open` shows the centered `680×480` guide instead of the palette; `--start-hidden` autostart alone never opens it. Press Enter immediately during the entrance animation; step 1→2→3 advances one step per press and auto-repeat does not skip. On step 2 toggle Files: the primary pill changes Skip→Continue and both advance. On step 3 press `Alt+Space`: keycaps highlight, preview appears and the guide stays visible; click a keycap, verify Esc cancels recording (a second Esc dismisses), record an unbound combo and confirm only TinySpot's line changes/reloads; `Super+Space` and conflicting bindings show a reason. Toggle **Launch at login** and verify the TinySpot line/disabled marker in `autostart.lua`. Get Started persists `hasCompletedOnboarding: true`, returns the surface to `750×475`, and focuses search. Reopen Settings → General → **Show Again**, press Esc and verify Settings returns focused and the flag stays complete; check `tinyspot onboarding` replay and `open` normal open. Use isolated temp `XDG_CONFIG_HOME` to avoid editing real Hyprland config when testing recording. |

For live action, window-switching, bookmark, file, clipboard, emoji, Google, lock, or Settings changes, repeat the relevant checks in live mode (without `--sample`):
- Verify real window focusing does not spawn unexpected duplicates, and terminal/app launches open in `$HOME` when `Path=` is absent/relative.
- Open Settings with `Ctrl+,` or `settings` (verify lazy load, visible focus in the Settings search field, single-click toggle switches, and tab switching across Bookmarks, Search, Appearance, General, Shortcuts). In General verify **Startup → Launch at login** reflects `hypr/autostart.lua`, toggles the TinySpot line and disabled marker cleanly, and falls back to `$XDG_CONFIG_HOME/autostart/tinyspot.desktop` when `autostart.lua` is absent (use an isolated temp `XDG_CONFIG_HOME` to avoid editing real Hyprland/autostart config). In Appearance verify: miniature theme previews match the active palette; selecting Default/Built-in/Omarchy tiles applies immediately; **Frosted Glass** shows theme-tinted blur over the wallpaper while **Solid** becomes fully opaque; **Light/Dark/System** updates TinySpot only and is disabled for native single-appearance themes; Omarchy search filters live and **Escape clears the search query first** before closing Settings; **Apply to desktop** appears only for Omarchy themes; **Reset appearance** restores only appearance/radius/display fields and shows the confirmation note. Press `Escape` to close Settings and verify search input regains focus immediately; clear any remaining query with `Escape`, then press `Escape` from empty search and verify the prior window restores with focus restoration enabled. Also verify the existing settings file's saved `themeId` survives an upgrade.
- Type `br ` (or configured bookmark prefix followed by Space) to enter bookmark mode, verify imported browser bookmarks display and open safely, and verify toggling a browser in Settings updates results immediately. Verify bare `br`, `em`, `f`, `cb`, and `gg` still search normal sources and never switch modes without Space. Disable file search, the emoji picker and browser bookmarks in turn and verify each prefix shows its off row with Settings access without entering the emoji grid or expanding the preview pane. Enter `cb ` with a large clipboard history and verify typing remains responsive while it loads, and that hiding cancels the load.
- Exercise `f ` filename mode, `= 2 + 2` calculator, `em ` emoji picker, `gg ` opt-in Google mode (if enabled), and a confirmed power command in a scratch session; verify the drawer names the consequence, holding Enter does not confirm, a fresh Enter runs, Escape cancels without a stale banner, source volumes/modes render cleanly, and footer hints never clip.
- Drag a nonselected file from global and dedicated file search to a file manager and an attachment target. Check vertical and horizontal drags, spaces, Unicode, `#` and `%`. Verify only the pressed item arrives, the original stays put and the panel hides. Place the destination directly behind the launcher. Verify the panel and preview disappear during the drag, only the filename badge follows the pointer, and the destination receives the drop. Release on a nonaccepting surface and verify the query, keyboard selection and search focus return. Drag again immediately and repeat with reduced motion. Retry after deleting a test file, then verify click, Enter, scrolling and preview resizing still work.
- In dedicated file mode with previews enabled on a `≥ 1024px` logical-width display, verify the layer expands from `750×475` to `1000×475` and returns on leaving file mode; arrow through image/text/folder/unsupported/missing files and confirm previous content never remains while selection changes, unsupported/missing show icon + metadata/explanation, and Enter opens immediately without waiting for a preview. Repeat in dedicated clipboard search (`cb `) with clipboard images and text entries: selected images show the bounded thumbnail, text shows the bounded excerpt, previous content clears on selection change, missing clipboard images report unavailable, and opt-in-off clipboard mode stays compact with its off row. Toggle with `Ctrl+Shift+P` and the header **Preview** pill in both modes (compact width when off), check the layer re-centers on expansion, then hide/leave clipboard mode and confirm previews/cache clear and no extra hidden CPU remains. On a narrow display verify dedicated file/clipboard search stays compact and omits the pane.
- Desktop entry fallback: after `install.sh`, open the app launcher (Super+Space) and confirm **TinySpot** appears with an icon; clicking it when the daemon is stopped starts the daemon and opens the palette (or the Welcome Guide on first run). If `Alt+Space` was already bound to another app, the installer leaves that binding untouched and TinySpot remains reachable from the app launcher/`tinyspot open`.
- For GPU-specific changes, repeat the affected checks with `--backend gpu`.

Record the build, backend, Hyprland version, monitor scales, cycle count, failures and skipped cases. `hyprctl activewindow` helps confirm the restored target, and `hyprctl layers` helps verify the test panel unmapped. Mark checks that need unavailable hardware or a live session as unverified.

## Cleanup

```bash
"$launcher" quit --socket "$test_dir/control.sock"
wait "$launcher_pid"
rmdir "$test_dir"
```
