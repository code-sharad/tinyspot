# Phase Changelogs

Chronological context log of every completed milestone and desktop-integration phase in `omarchy-launcher`. Add a new Markdown file here whenever a phase or significant change lands so decisions, files touched, verification results, and open follow-ups stay easy to review.

| Date | Phase | Status | Summary |
| --- | --- | --- | --- |
| 2026-12-28 | [M0 — Prove the panel](M0-prove-the-panel.md) | Closed | Benchmarked Blood, GTK4, and Qt Quick; chose Qt Quick + `layer-shell-qt` (`--backend software` default); built M0 palette, IPC, theme follower, and live Hyprland layer verification |
| 2026-12-28 | [M1 — Core & adapters](M1-core-and-adapters.md) | In progress (core committed) | Added `.desktop` scanner, Hyprland socket/event adapter, git worktree store, allowlisted Night Light control, live ranking/disambiguation/stale-target safety, monochrome palette UI, and M1 test suite (`ca9dc1e`) |
| 2026-12-28 | [XDG icons, bookmarks, themes & settings](bookmarks-settings-and-icons.md) | In progress (committed) | Added real XDG app icons (`1c4e49b`), multi-browser bookmarks, theme picker, and Settings view (`9d3c430`), OS browser scanning + Brave Origin (`680b662`), and dynamic `libsqlite3`, async scanning, v2 opt-out settings, custom paths, and lazy-loaded Settings (`a179c4a`) |
| 2026-12-28 | [Desktop integration — `ALT + SPACE` binding](desktop-integration-alt-space.md) | Done | Removed `ALT + SPACE` from untouched shortcuts in `AGENTS.md`, bound it in `~/.config/hypr/bindings.lua` via `o.rebind`, and validated Hyprland reload cleanly |
