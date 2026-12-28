# Live Hyprland checklist

[Repository instructions](../AGENTS.md) · [Performance method](PERFORMANCE.md)

## Setup

From the project root, build the launcher and start an isolated software-mode instance. The sample dataset makes results predictable and simulates app actions.

```bash
./bin/build
test_dir=$(mktemp -d "${XDG_RUNTIME_DIR:?}/launcher-check.XXXXXX")
launcher=./build/omarchy-launcher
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
| Drawer and shortcuts | Search `chrome` and press Ctrl+K. Type `inc` and confirm it filters the actions. Press Alt+I. The drawer closes and the footer reports **Open incognito window**. Repeat with Enter on the highlighted action and verify the same outcome. |
| Navigation and cancellation | Search `atl`. Move the selection with Up and Down. Open the drawer with Ctrl+K, then press Escape once. The drawer closes and the query and selected row remain. Press Escape again. The panel disappears and the previously focused window immediately accepts typing. |
| Repeated use | Repeat open, immediate `atl`, Escape, then type a character in the scratch window. Record the cycle count. Pass with zero missing or extra characters and zero stuck keyboard grabs. Use 100 cycles for the roadmap’s full desktop regression check. |
| Desktop transitions | Repeat the focus check over a fullscreen window. Lock while the panel is open and verify typing goes to the lock screen. After unlock, dismiss the panel if it returns and verify the desktop receives input. On a mixed-scale setup, repeat on each monitor and after disconnecting the monitor hosting the panel. The next open must be usable on a connected display. |

For live action, window-switching, bookmark, or Settings changes, repeat the relevant checks in live mode (without `--sample`):
- Verify real window focusing does not spawn unexpected duplicates.
- Open Settings with `Ctrl+,` (verify lazy load and tab switching across Bookmarks, Appearance, General, Shortcuts), press `Escape`, and verify search input regains focus immediately; press `Escape` again and verify the prior window restores.
- Type `br` (or configured bookmark prefix) to enter bookmark mode, verify imported browser bookmarks display and open safely, and verify toggling a browser in Settings updates results immediately.
- For GPU-specific changes, repeat the affected checks with `--backend gpu`.

Record the build, backend, Hyprland version, monitor scales, cycle count, failures and skipped cases. `hyprctl activewindow` helps confirm the restored target, and `hyprctl layers` helps verify the test panel unmapped. Mark checks that need unavailable hardware or a live session as unverified.

## Cleanup

```bash
"$launcher" quit --socket "$test_dir/control.sock"
wait "$launcher_pid"
rmdir "$test_dir"
```
