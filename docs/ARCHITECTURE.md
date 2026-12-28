# Architecture

[Project guide](../README.md) · [Blood UI](BLOOD-WAYLAND.md) · [Performance](PERFORMANCE.md)

The UI decision is settled. The process model, search language and storage engine below are proposals. M0 uses an in-process fixture so that a search backend cannot hide a UI problem.

## From keystroke to action

1. A Hyprland binding sends a toggle request to the resident Blood UI. Capture the previously focused window before mapping the palette.
2. The panel takes keyboard focus and draws the field and cached local suggestions. It can accept input while the search service starts.
3. Each edit creates a new query generation. Search the hot app, window and project indexes first. Run filename search separately so disk work never blocks typing.
4. Merge matching results by stable identity. Drop responses from earlier generations. After manual navigation, preserve the selected identity across updates.
5. Enter names the selected item and action. Recheck the live target, dismiss the palette and transfer focus. On cancellation, restore the prior window when it still exists.
6. Save a successful selection only when learning is enabled. Discard the raw query. Never learn from clipboard items or other sensitive sources.

## Component boundaries

| Component | Responsibility | Failure behavior |
| --- | --- | --- |
| Blood UI | Wayland surface, text input, result rows, actions, themes, accessible labels | Release keyboard focus on error. Keep the stock menu usable. |
| Search service, initially proposed in Rust | Query parsing, cancellation, ranking and bounded results | Reconnect without blocking the UI. Disable stale actions. |
| Hyprland adapter | Window, focus, monitor and workspace events | Rebuild state after reconnect. Mark window search unavailable until refreshed. |
| Omarchy adapter | Allowlisted desktop commands and theme data | Hide unavailable controls. Keep general search active. |
| Local index | Filename metadata, pins, stable preferences and optional usage counts | Serve a bounded partial index during rebuild. Handle deleted files gracefully. |
| Optional providers | Editor, terminal, browser, agent and remote integrations | Isolate crashes and timeouts. Never hold up the first local result. |

For M1, compare a single-process Blood search implementation against a small Rust service if the extra boundary offers measurable benefits. Evaluate latency, memory, recovery after a crash, packaging and maintenance. Avoid shipping two permanent implementations.

If using a service, communicate through a user-private Unix socket under `$XDG_RUNTIME_DIR`. Version messages and limit message length and result count. A query carries a generation, text, source scope and result limit. A result carries its generation, stable ID, source, title, detail, primary action and optional secondary actions. Use opaque action IDs and structured arguments. Never interpolate query text into a shell command.

## Search and ranking

- Normalize text for matching while preserving original names and paths for display. Prefer exact names, then word prefixes, then fuzzy matches.
- Use pins, current project, recent successful choices and frequency to break close ties. Keep a deterministic final tie-breaker and make ranking resettable.
- Prefer a relevant running window over a generic launch result. Distinguish multiple live windows by branch, workspace or path. Never merge two worktrees solely because they have the same repository name.
- Keep a bounded set of highest-ranked results per source. Do expensive previews only after selection. Stop obsolete work promptly.

## Project identity

Use the canonical worktree directory as the initial local project key. Keep repository identity, current branch, window handles, terminal sessions and listening processes as separate attributes. Branch names can change and several repositories can all have a branch named `main`.

| Evidence | Behavior |
| --- | --- |
| User linked a live window to a worktree | Prefer it after validating the window still exists and belongs to the same session |
| Supported editor reports the exact worktree directory | Offer a direct switch when the match is unique |
| Terminal integration reports a directory under the worktree | Offer the matching session with its path visible |
| Only a similar title, branch name or port is known | Show candidates and ask the user to choose |
| Previous window or process disappeared | Remove the stale association and refresh, without relaunching automatically |

Do not persist live window IDs across logins. Before stopping a process, recheck its identity and ownership and show the exact target in a confirmation. Reject stale actions when a port or process ID has been reused.

## Storage and privacy

Use XDG configuration for settings, state for optional preferences and learning, and cache for rebuildable indexes. SQLite is a candidate for metadata. Keep active windows and session associations in memory. Index selected directories incrementally and rescan affected roots after missed filesystem events. Exclude private and generated directories by default. Avoid following symlinks outside selected roots.

Keep clipboard history disabled by default. Prefer reading an existing history provider on explicit request over collecting another copy. Explain whose data a clear action affects. Never log clipboard text, queries, tokens, file contents or sensitive titles. Clear visible private information on screen lock.

## Extensions and network access

A provider receives only the minimum input for its declared task. Enforce time and output limits, make every provider removable and keep network sources off until enabled. Separate processes help contain crashes. They still inherit user permissions unless sandboxed. Document the actual isolation guarantees and require trusted providers until permissions can be enforced. Defer an open catalog until there is a review and revocation process.
