# Features and interactions

[Project guide](../README.md) · [Roadmap](ROADMAP.md)

These are proposed behaviors. The milestone column identifies the earliest planned release for each capability.

## Using the palette

Open it on the active display. The search field is ready immediately. When empty, show a short list of pinned actions and recently used non-sensitive targets. Typing searches across enabled local sources. A prefix can narrow a noisy result set. Basic use never requires learning a prefix.

Each row has a recognizable name, one useful clue such as a branch or folder, and a verb indicating what Enter will do. Display enough path information to disambiguate similar names. Use text alongside icons and preserve contrast across light and dark themes.

| Input | Behavior |
| --- | --- |
| Configurable shortcut | Toggle the palette. Offer Super+Space only if the user chooses to replace the Omarchy menu binding. |
| ↑ / ↓ | Move selection while keeping typing focus in search. |
| Enter | Perform the visible primary action on the selected identity. |
| Ctrl+K | Show secondary actions for that item, with keyboard filtering. |
| Escape | Close the action list first, then dismiss the palette and restore focus. |
| Ctrl+Backspace | Delete the preceding word in the query. |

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
| M2 | `theme` | Browse installed Omarchy themes | Preview and apply, cancel restores the previous theme |
| M2 | `wifi` | Open network controls | Show current state if available |
| M2 | `settings` | Configure shortcut, appearance and enabled sources | Reset ranking, exclusions and stored data |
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
