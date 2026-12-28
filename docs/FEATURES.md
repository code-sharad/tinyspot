# Features and interactions

[Project guide](../README.md) · [Roadmap](ROADMAP.md)

This document records target behavior and the implemented early slices. The milestone column identifies the earliest planned release for each capability; phase changelogs record what has shipped.

## Using the palette

Open it on the active display. The search field is ready immediately. When empty, show a short ranked list of available local targets (pinned actions remain planned). Typing searches across enabled local sources. A prefix can narrow a noisy result set. Basic use never requires learning a prefix.

Each row has a recognizable name, one useful clue such as a branch or folder, and a verb indicating what Enter will do. Display enough path information to disambiguate similar names. Dimensional icons carry file and entry type while text keeps names, paths and history indexes scannable; restore type descriptors when icons are disabled and preserve contrast across light and dark themes.

| Input | Behavior |
| --- | --- |
| `Alt+Space` (configurable) | Toggle the palette, or open the Welcome Guide on the first user-initiated open of a fresh install. Leaves `Super+Space` (stock Omarchy menu) untouched. |
| ↑ / ↓ or `Ctrl+N` / `Ctrl+P` | Move selection while keeping typing focus in search. |
| Enter | Perform the visible primary action on the selected identity (or open the drawer when ambiguous). |
| `Ctrl+K` | Show secondary actions for that item, with keyboard filtering and `Alt+<key>` action shortcuts. |
| `Ctrl+,` | Open or close the lazy-loaded Settings view (Bookmarks, Search, Appearance, General, Shortcuts). |
| `Ctrl+U` | Clear the current query. |
| `Ctrl+Backspace` | Delete the preceding word in the query. |
| `Ctrl+V` | Paste normalized text into the query. |
| `Ctrl+Shift+P` | Toggle previews on/off for dedicated file and clipboard search (persisted; the header **Preview** pill toggles it in either mode). |
| `<prefix> <query>` (default `br`) | Enter bookmark search mode across enabled Chromium/Gecko browsers (configurable prefix). |
| `<prefix> <query>` (default `f`) | Search the in-memory filename index across configured roots (configurable prefix); root management and rescan live in Settings → Search. When previews are enabled and the screen is wide enough, dedicated file search expands with a right-hand preview pane. |
| `<prefix> <query>` (default `cb`, opt-in) | Browse Omarchy clipboard history; off by default, reads `$XDG_STATE_HOME/omarchy/clipboard-history.json` on demand and clears memory on hide/dismiss/lock/disable. Dedicated clipboard search expands with a preview pane for selected clipboard images (actual bounded thumbnail) and clipboard text (bounded excerpt). |
| `<prefix> <query>` (default `em`) | Open the 8-column labeled emoji grid with category tabs, search, Frequently used category, and copy/label actions. `Alt+Down` opens the category picker from the keyboard. |
| `<prefix> <query>` (default `gg`, opt-in) | Search Google with live autocomplete suggestions; Enter opens the typed query or selected suggestion in the default browser. Typing `gg ` while off shows an explicit opt-in row. |
| `= <expr>` or math-shaped input | Evaluate bounded arithmetic, percentages, constants/functions, base conversions, and unit/temperature conversions locally; strict 3-digit grouping at top level, comma-separated function arguments. |
| `Escape` | Clear the open menu/action search, then the main query, then go back a screen; with nothing left, close Settings or dismiss the palette and restore focus. |

Previews apply only to dedicated file and clipboard search: normal application search, global search that includes files, narrow displays, and preview-disabled mode keep the compact launcher. Moving selection immediately shows the new item's name/entry, type and source while hiding the previous image/text. After a `70 ms` settle, one worker loads a bounded `384×384` thumbnail for file images (PNG/JPEG/WebP/GIF first frame), PDFs (first page + page count), videos (representative frame + duration/dimensions), or clipboard image paths using the same decoder limits/cache; PDFs and videos check existing freedesktop thumbnail caches first (`$XDG_CACHE_HOME/thumbnails/{x-large,large,xx-large,normal}`) before falling back to bounded, cancellable, no-shell subprocesses (`pdftoppm`/`pdfinfo`, `ffmpegthumbnailer`/`ffmpeg`/`ffprobe`). Plain-text/source/Markdown excerpts read ≤ 16 KiB and render a capped excerpt; clipboard text uses bounded in-memory history text (no disk read/temp file). Folders show icon and path; unsupported files show icon + metadata + explanation; missing files/clipboard images say unavailable; disabled file or clipboard search stays compact and shows its off row with Settings access. List rows stay lightweight and never decode unselected clipboard images. Cache is memory-only (shared 2 MiB image budget) and cleared on hide, dismiss, lock, disable, leaving file/clipboard mode, or clearing clipboard memory; there is no filesystem watcher or background work while hidden. Preview work never delays typing, Enter or Escape.

A late result must never steal a manually selected row. If the target disappears, explain what changed and let the user choose again. Show “No matching windows” for a completed empty window search and “Window search unavailable” when the compositor connection is down. Disabled sources explain that they are off and offer Settings instead of silently falling back to global results. Copy actions that stay in the launcher (calculator results, file paths, bookmark and Google URLs) keep the palette open with brief feedback; copying an emoji or clipboard entry closes the palette for the paste workflow.

## Capability map

| Milestone | Search example | Main action | Other actions and limits |
| --- | --- | --- | --- |
| M1 | `chr` | Focus an existing Chrome window or launch Chrome | Choose a particular window or open a new one |
| M1 | `atlas` | Focus a linked editor showing the correct worktree | Choose the related terminal or a different branch |
| M1 | `night light` | Inspect the current Omarchy setting | Toggle explicitly, then refresh the status |
| M1/M2 *(implemented)* | `stay awake`, `screenshot window`, `toggle microphone`, `suspend`, `set reminder` | Run an allowlisted Omarchy command with its own dimensional result icon | 16 everyday controls add window/full-screen capture, screen recording/stop, microphone/speaker, Wi-Fi/Bluetooth/touchpad, wallpaper picker, color picker, window gaps/transparency, workspace layout, Suspend and Set Reminder; destructive power commands (Shutdown, Restart, Logout, Suspend) require explicit confirmation in the action drawer; Stay Awake status refreshes live; capture, picker and reminder actions dismiss before running |
| M2 *(implemented early)* | `invoice pdf` | Open a matching file in a chosen directory | In-memory filename index across selected roots; reveal folder, copy path, copy filename; `f ` prefix + opt-in global file results; dedicated file mode expands to a bounded preview pane (images/text/folders/unsupported metadata; memory-only cache, no watcher, `Ctrl+Shift+P` toggle) |
| M2 *(implemented early)* | `12*84` / `100 c to f` | Display and copy the result | Bounded local arithmetic, percentages, functions, bases, and unit/temperature conversions; strict grouping and function-argument comma handling |
| M2 *(implemented early)* | `clip meeting` | Copy a previous text item | Opt-in Omarchy history on demand; paste/open actions; clear-in-memory action (does not delete Omarchy history); dedicated clipboard mode shows bounded image thumbnails and text excerpts in the preview pane |
| M2 *(implemented early)* | `br qt` | Open a matching deduplicated bookmark in default browser | Auto-discovers installed Chromium & Gecko browsers (plus Flatpak/Snap and custom paths); `Alt+O` opens in source browser; opt-out toggles in Settings |
| M2 *(implemented early)* | `gg qt wayland` | Open Google results for the typed query or selected suggestion | Opt-in network source (off by default); live Google suggestions debounce, time out, cancel stale requests, retry after failures, and clear on hide/dismiss/lock; `Alt+C` copies the search URL; can disable suggestions separately |
| M2 *(implemented early)* | `em rocket` | Copy emoji / emoji+label / label | Labeled 8-column grid with category tabs, search, hover preview, and adaptive Frequently used category |
| M2 *(implemented early)* | `theme` | Browse **TinySpot** default (Light/Dark/System variants using the ReUI Light/Dark palettes; legacy `reui` ids migrate), Follow Omarchy, built-in presets (Graphite Dark, Paper Light, T3 Code Dark) and installed Omarchy themes with miniature palette previews | Live picker applies each theme's full semantic palette/accents/borders/contrast-corrected colors; **Frosted Glass** (theme-tinted compositor blur) or **Solid** surface mode; **Apply to desktop** (`omarchy-theme-set`) stays separate; searchable Omarchy list, Reset appearance; cancel-rollback preview pending |
| M2 | `wifi` | Open network controls | Show current state if available |
| M2 *(implemented early)* | `Ctrl+,` / `settings` | Configure bookmarks, search sources, appearance (theme previews, Light/Dark/System, Frosted Glass/Solid), corner radius, enabled sources, and behavior | Reset defaults, independent Reset appearance, diagnostics, prefix collision validation, path errors, ranking reset, file preview toggle, and reload/rescan controls implemented; shortcut editor and full data deletion/export pending |
| M3 | `atlas fix-login` | Resolve repository and worktree automatically | Focus editor, attach terminal or open project folder |
| M3 | `port 3000` | Inspect the listening process and project | Open a verified local URL, confirm before stopping a process |
| M3 | `agent` | Find a session waiting for input | Focus it through a supported integration, omit prompt content |
| M3 | `yesterday pdf` | Filter local PDF filenames by modification date | Show the interpreted date range and allow editing |
| M4 | `pr 42` | View the pull request for the selected repository | Optional authenticated provider, explicit checkout |
| M4 | `docker` | Inspect containers | Explicit start, stop and restart actions |
| M4 | `atlas docs` | Focus a related browser tab | Optional browser integration with user-granted access |
| M4 | `deploy` | Show configured project workflows | Preview the repository, environment and command before confirmation |

## What “resume” means

**M1** focuses a running window chosen from a manually linked set. **M3** discovers supported live sessions using reliable identifiers. Offer to open a missing editor or terminal only when the user chooses that action. A separate future experiment could restore selected applications after reboot. Never promise restoration of unsaved buffers or arbitrary process state.

## Personalization and privacy

Prefer exact matches, user pins, then strong contextual matches and recent successful choices. Make learned ranking optional and resettable. Keep raw queries, clipboard contents and private window titles out of analytics and diagnostic logs. Hide/clear private sources on screen lock (Hyprland `j/locked` polling clears clipboard/Google caches and query and dismisses the panel). Search only folders the user selects.

## Welcome Guide

Fresh installs show a three-step Welcome Guide in a centered `680×480` modal inside the existing layer-shell surface instead of the palette on the first user-initiated open. It is lazy-loaded and released on close, and every step is optional:

1. **Welcome** — logo/glow entrance, title/tagline and a 2-row feature tile grid with hover/stagger.
2. **Make It Yours** — opt-in feature switches (Applications & Windows, Files, Browser Bookmarks, Clipboard History, Google Search). Skip and Continue both advance; the label switches to Continue after a change.
3. **Try Your Shortcut** — tactile Alt+Space keycaps, live press confirmation with a launcher preview, click-to-record custom shortcut with conflict checks, and a **Launch at login** switch backed by Hyprland's `autostart.lua`.

Completing or dismissing marks `hasCompletedOnboarding` in `settings.json`; Reset defaults preserves it. Entry points that work without the shortcut include the desktop-entry icon installed by `install.sh`, `tinyspot open`, `tinyspot onboarding` (replay), the tray icon, and Settings → General → Welcome Guide → **Show Again** (returns to Settings when closed). **Launch at login** is also exposed under Settings → General → **Startup**, backed by `hypr/autostart.lua` (with its disabled marker) on Omarchy or `$XDG_CONFIG_HOME/autostart/tinyspot.desktop` when `autostart.lua` is absent. The installer leaves an existing non-TinySpot `Alt+Space` binding untouched and points to the app launcher/Welcome Guide to choose another shortcut. Shortcut and launch-at-login edits touch only TinySpot-managed lines or files, use atomic writes, reload and verify via Hyprland with rollback, and respect reduced-motion preferences.

## Desktop integration and tray

The daemon can also run with a lightweight StatusNotifierItem tray icon (via `Qt6::DBus`, no Qt Widgets): left-click toggles the launcher and the right-click menu offers **Open/Hide Launcher**, **Settings**, **Refresh Index**, **Restart**, and **Quit**. Restart cleanly restarts the transient `tinyspot.service` when systemd-supervised, otherwise respawns standalone with preserved flags. Use `--no-tray` to opt out. `install.sh` also installs `~/.local/share/applications/tinyspot.desktop` with an icon so TinySpot is reachable from the desktop app launcher; `tinyspot open` starts the hidden daemon when needed.

## Later experiments

Evaluate local file content search, snippets, SSH targets, unit conversion, reminders, shared workflows and an extension catalog after the core experience is reliable. Optional natural-language search may propose a filter or action. Send data to an external service only after the user chooses that service and submits a request. The launcher must remain fully usable offline.
