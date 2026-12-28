# Phase Changelogs

Chronological context log of every completed milestone, feature batch, and desktop-integration phase in `tinyspot`. Add a new Markdown file here whenever a phase or significant change lands so decisions, files touched, verification results, and open follow-ups stay easy to review.

**Latest verification (2026-12-28):** `./bin/test` 5/5 suites pass (zero compiler warnings), `qmllint` clean, hidden idle live daemon PSS 29.7 MiB (< 40 MiB target), offscreen sample warm `frameSwapped` proxy 0.12 ms med / 0.19 ms p95.

| Date | Phase | Status | Summary |
| --- | --- | --- | --- |
| 2026-12-28 | [M0 — Prove the panel](M0-prove-the-panel.md) | Closed | Benchmarked Blood, GTK4, and Qt Quick; chose Qt Quick + `layer-shell-qt` (`--backend software` default); built M0 palette, IPC, theme follower, and live Hyprland layer verification |
| 2026-12-28 | [M1 — Core & adapters](M1-core-and-adapters.md) | In progress (core committed) | Added `.desktop` scanner, Hyprland socket/event adapter, git worktree store, allowlisted Night Light control, live ranking/disambiguation/stale-target safety, monochrome palette UI, and M1 test suite (`ca9dc1e`) |
| 2026-12-28 | [XDG icons, bookmarks, themes & settings](bookmarks-settings-and-icons.md) | Implemented (committed; tests verified) | Added real XDG app icons (`1c4e49b`), multi-browser bookmarks, theme picker, and Settings view (`9d3c430`), OS browser scanning + Brave Origin (`680b662`), and dynamic `libsqlite3`, async scanning, v2 opt-out settings, custom paths, and lazy-loaded Settings (`a179c4a`) |
| 2026-12-28 | [Search features, power commands, emoji, Google & themes](search-features-and-themes.md) | Implemented (committed) | Added calculator, filename index, clipboard history, curated Omarchy commands, adaptive ranking, theme symlink watching (`68454ba`), confirmed power commands (`f8687e6`), emoji picker (`8567192`, `3a8fbfe`), Google search/suggestions (`2e95b56`), and ReUI/T3 themes + unified frosted layout (`fdedf9b`, `6a4ce40`, `2aba3e2`, `31c41f2`, `aa6d193`) |
| 2026-12-28 | [Bug-fix pass, hardening & tray icon](bug-fix-pass-and-tray.md) | Done (committed, verified) | Step 1 launch cwd/toggles/settings focus (`98a1d48`), Step 4 radius/prefix/theme watchers (`50815e9`), Step 3 calculator/Google/IPC/URL/worktree hardening (`8577b0d`), Step 2 status/footer/reset/roots/Stay Awake/lock (`fb4722d`), tray icon (`df053cf`), and remaining scan/process/calculator cleanup (`3af62a9`); 5/5 tests + clean qmllint; hidden idle PSS 29.7 MiB |
| 2026-12-28 | [Desktop integration — `ALT + SPACE` binding](desktop-integration-alt-space.md) | Done | Removed `ALT + SPACE` from untouched shortcuts in `AGENTS.md`, bound it in `~/.config/hypr/bindings.lua` via `o.rebind`, and validated Hyprland reload cleanly |
