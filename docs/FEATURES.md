# Features and interactions

[Project guide](../README.md) · [Roadmap](ROADMAP.md)

These are proposed behaviors. The milestone column identifies the earliest planned release for each capability.

## Using the palette

Open it on the active display. The search field is ready immediately. When empty, show a short list of pinned actions and recently used non-sensitive targets. Typing searches across enabled local sources. A prefix can narrow a noisy result set. Basic use never requires learning a prefix.

Each row has a recognizable name, one useful clue such as a branch or folder, and a verb indicating what Enter will do. Display enough path information to disambiguate similar names. Use text alongside icons and preserve contrast across light and dark themes.

| Input | Behavior |
| --- | --- |
| `Alt+Space` (configurable) | Toggle the palette. Leaves `Super+Space` (stock Omarchy menu) untouched. |
| ↑ / ↓ or `Ctrl+N` / `Ctrl+P` | Move selection while keeping typing focus in search. |
| Enter | Perform the visible primary action on the selected identity (or open the drawer when ambiguous). |
| `Ctrl+K` | Show secondary actions for that item, with keyboard filtering and `Alt+<key>` action shortcuts. |
| `Ctrl+,` | Open or close the lazy-loaded Settings view (Bookmarks, Appearance, General, Shortcuts). |
| `Ctrl+U` | Clear the current query. |
| `Ctrl+Backspace` | Delete the preceding word in the query. |
| `Ctrl+V` | Paste normalized text into the query. |
| `<prefix> <query>` (default `br`) | Enter bookmark search mode across enabled Chromium/Gecko browsers (configurable prefix). |
| `<prefix> <query>` (default `gg`, opt-in) | Search Google with live autocomplete suggestions; Enter opens the typed query or selected suggestion in the default browser. Typing `gg` while off shows an explicit opt-in row. |
| `Escape` | Close Settings or the action drawer first, then dismiss the palette and restore focus. |

A late result must never steal a manually selected row. If the target disappears, explain what changed and let the user choose again. Show “No matching windows” for a completed empty window search and “Window search unavailable” when the compositor connection is down.

## Capability map

| Milestone | Search example | Main action | Other actions and limits |
| --- | --- | --- | --- |
| M1 | `chr` | Focus an existing Chrome window or launch Chrome | Choose a particular window or open a new one |
| M1 | `atlas` | Focus a linked editor showing the correct worktree | Choose the related terminal or a different branch |
| M1 | `night light` | Inspect the current Omarchy setting | Toggle explicitly, then refresh the status |
| M2 | `invoice pdf` | Open a matching file in a chosen directory | Reveal folder, copy path, exclude folder |
| M2 | `12*84` | Display and copy the result | Parse bounded arithmetic locally |
| M2 | `clip meeting` | Copy a previous text item | Opt-in history, explicit source, pause, delete or clear |
| M2 *(implemented early)* | `br qt` | Open a matching deduplicated bookmark in default browser | Auto-discovers installed Chromium & Gecko browsers (plus Flatpak/Snap and custom paths); `Alt+O` opens in source browser; opt-out toggles in Settings |
| M2 *(implemented early)* | `gg qt wayland` | Open Google results for the typed query or selected suggestion | Opt-in network source (off by default); live Google suggestions debounce, time out, cancel stale requests, and clear on hide; `Alt+C` copies the search URL; can disable suggestions separately |
| M2 *(partial)* | `theme` | Browse built-in presets and installed Omarchy themes | Live picker & desktop apply (`omarchy-theme-set`) in Settings; cancel-rollback preview pending |
| M2 | `wifi` | Open network controls | Show current state if available |
| M2 *(partial)* | `Ctrl+,` / `settings` | Configure bookmarks, appearance, corner radius, enabled sources, and behavior | Reset defaults and diagnostics implemented; shortcut editor, ranking reset, and data deletion pending |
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

Prefer exact matches, user pins, then strong contextual matches and recent successful choices. Make learned ranking optional and resettable. Keep raw queries, clipboard contents and private window titles out of analytics and diagnostic logs. Hide private sources when locked. Search only folders the user selects.

## Later experiments

Evaluate local file content search, snippets, SSH targets, unit conversion, reminders, shared workflows and an extension catalog after the core experience is reliable. Optional natural-language search may propose a filter or action. Send data to an external service only after the user chooses that service and submits a request. The launcher must remain fully usable offline.
