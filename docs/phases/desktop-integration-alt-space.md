# Desktop Integration — `ALT + SPACE` Binding

- **Date:** 2026-12-28
- **Status:** Done
- **Related files:** [AGENTS.md](../../AGENTS.md) · [README.md](../../README.md) · `~/.config/hypr/bindings.lua`

## Goal

Assign `ALT + SPACE` to toggle `omarchy-launcher` and remove `ALT + SPACE` from the untouched-shortcuts guardrail in `AGENTS.md` (keeping `SUPER + SPACE` for the stock Omarchy menu untouched).

## What changed

1. **`AGENTS.md` (line 30)**
   - Updated the desktop invariant from leaving both `SUPER + SPACE` and `ALT + SPACE` untouched to:
     > Leave the stock Omarchy menu shortcut (`SUPER + SPACE`) untouched (`ALT + SPACE` is assigned to `omarchy-launcher`).

2. **`~/.config/hypr/bindings.lua` (lines 29–30)**
   - Checked stock bindings first:
     - `/usr/share/omarchy/default/hypr/bindings/dictation.lua:29` binds `ALT + SPACE` to **Toggle dictation** (`omarchy-dictation toggle`).
     - `/usr/share/omarchy/default/hypr/bindings/utilities.lua:4` binds `SUPER + ALT + SPACE` to **Apps** (`{ ipc = "omarchy.dock.apps" }`).
   - Replaced the user's existing `hl.unbind("ALT + SPACE")` with:
     ```lua
     -- Replace ALT + SPACE (stock Omarchy: toggle dictation; previously unbound) with Omarchy Launcher.
     o.rebind("ALT + SPACE", "Omarchy Launcher", "/home/sharad/Work/omarchy-launcher/build/omarchy-launcher toggle")
     ```

3. **`README.md` (line 18)**
   - Updated the stale comment that previously called `SUPER + ALT + SPACE` unassigned to reference `ALT + SPACE` in `~/.config/hypr/bindings.lua`.

## Verification

- `hyprctl reload` → `ok` (run outside sandbox for Hyprland IPC access).
- `hyprctl configerrors` → empty (no errors).
- Inspected `git diff AGENTS.md README.md` to confirm repo edits stayed scoped to the task.

## Open follow-up

- `ALT + SPACE` invokes `toggle` against the running warm daemon, so `./build/omarchy-launcher serve --start-hidden` must be running. Optionally add `o.launch_on_start("/home/sharad/Work/omarchy-launcher/build/omarchy-launcher serve --start-hidden")` to `~/.config/hypr/autostart.lua` for automatic startup at login.
- Note: `docs/ROADMAP.md` line 15 still documents the historical M0 invariant accurately (both `SUPER + SPACE` and `ALT + SPACE` were untouched during M0).
