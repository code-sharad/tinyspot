# Changelog

## Unreleased

- Match the Settings window and sidebar corners to the launcher's superellipse geometry and hide the launcher panel behind Settings, removing the broken corner crescents.
- Fix result, emoji and Settings scrollbar thumbs: keep minimum-length thumbs clamped inside the viewport track instead of painting into the footer strip, and rasterize the pill with QPainter antialiasing so rounded ends stay smooth at fractional display scales.
- Keep the first and last result rows crisp at rest, increase the list top inset, and never fade the selected row; a soft edge dissolve (80px, 35% floor) applies only while scrolling past an edge and also fades emoji grid cells at mid-list while keeping the selected cell crisp.
- Add 16 everyday Omarchy system actions (screenshot window/full screen, screen recording/stop, microphone, speaker, Wi-Fi, Bluetooth, touchpad, wallpaper picker, color picker, window gaps, window transparency, workspace layout, suspend, set reminder), each with its own custom dimensional result icon and fixed allowlisted arguments.
- Add dimensional illustrated result icons for files, clipboard entries, system controls and launcher kinds, omitting redundant row type descriptors while icons are shown and restoring them when icons are disabled.
- Align the footer strip tint to the panel's superellipse bottom corners, removing the dark crescent/break at the bottom rim.
- Add a first-launch Welcome Guide (Welcome feature tiles, opt-in source switches, interactive shortcut test/record, launch-at-login switch) with reduced-motion support, Settings replay, `680×480` modal surface, conflict-safe Hyprland updates, and an app launcher `.desktop` entry fallback; `tinyspot open`/`tinyspot onboarding` work with or without a bound shortcut.
- Search installed apps and open Hyprland windows, focus an existing window or launch a new instance.
- Preview the selected file in dedicated file search: bounded image/text/folder states, one background worker, 2 MiB decoded cache, 70 ms debounce, no disk cache or watcher, compact outside dedicated search, `Ctrl+Shift+P` toggle.
- Polish dedicated search modes: remove the header mode chip across Emoji/Files/Bookmarks/Google/Clipboard, remove redundant trailing kind labels in dedicated modes, make the preview pane width resizable (`240–520px`) by dragging its invisible-at-rest vertical boundary, and keep the preview card without a permanent divider rule.
- Preview clipboard entries in dedicated clipboard search: selected images show bounded thumbnails through the same worker/cache and clipboard text shows a bounded in-memory excerpt; disabled clipboard mode stays compact with its off row, and clipboard previews clear with clipboard memory, lock, hide, dismiss, disable, or leaving the mode.
- Register Git worktrees and link editor and terminal windows for the current session.
- Search filenames, bookmarks and emoji, evaluate expressions and run curated Omarchy controls.
- Optionally search clipboard history or use Google search and suggestions.
- Adjust sources, prefixes, ranking and appearance in Settings. Toggle the panel from the tray.
- Build and test the Qt Quick launcher on Arch Linux with GitHub Actions.
- Install with one command using `install.sh` on Arch Linux and Omarchy.

See the [engineering log](docs/phases/README.md) for implementation history and verification notes.
