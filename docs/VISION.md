# Vision

[Project guide](../README.md) · [Roadmap](ROADMAP.md)

## One shortcut to get back to work

People remember the project, the branch, a fragment of a filename or a port number. They often forget the workspace, terminal tab or application that owns it. Let them search by the clue they remember and act on the result immediately.

Start with developers who keep several projects and worktrees open on Omarchy. They switch between an editor, terminal, browser and coding agents many times a day. They are likely to notice both a dropped keystroke and a launcher that opens a second copy of the wrong project.

The longer-term audience is anyone who uses a keyboard to navigate Linux. A person looking for yesterday’s PDF should get the same predictable experience as someone looking for a Git worktree.

## Why someone would switch

[Omarchy Spotlight](https://github.com/maajix/omarchy-spotlight) already brings applications, files, clipboard and desktop controls together. [Vicinae](https://github.com/vicinaehq/vicinae) has an extension ecosystem and [Walker](https://github.com/abenz1267/walker) offers many configurable sources. [Omarchy Workspaces](https://github.com/HarkerSoftware/omarchy-workspaces) tackles saved projects and window restoration.

Our bet is that **accurate project switching directly from ordinary search** is valuable enough to change a daily habit. Someone typing `atlas` should see which branch is open, where it is and what Enter will do. When the evidence is weak, show the choices. A confident wrong switch costs more time than a second keystroke.

## Product principles

1. **Protect the first keystroke.** Start accepting input as soon as the panel appears. Keep the query and selected item steady as results arrive.
2. **Prefer existing work.** Focus the matching window before offering a new instance. A separate action always allows opening a new one.
3. **Explain actions.** Show the verb, target and relevant context. Require an explicit choice for side effects such as stopping a process.
4. **Work offline.** Local search stays useful with networking disabled. Private sources are optional and removable.
5. **Respect the desktop.** Follow Omarchy’s theme, preserve existing shortcuts and return focus on dismissal.
6. **Earn speed claims.** Publish reproducible measurements, including missed frames, memory use and incorrect results.

## How to validate demand

Recruit five Omarchy users who work across multiple repositories. Watch each person find an existing editor, switch between two branches, recover a terminal and locate a recent file with their current tools. Repeat with the prototype, alternating which tool goes first.

Record completion time, wrong selections, duplicate windows and the number of times they needed the mouse. Ask which task they would miss most after a week. Collect observations with consent and avoid capturing real queries or paths.

A proposed early signal is three of five users voluntarily keeping the shortcut after seven days. This small trial guides the next iteration. A larger, more varied group is needed before making market claims.

## Path to adoption

- **Omarchy** — Ship a reversible install and a short uncut demo of the two-worktree task. Publish the benchmark harness alongside the release. Invite users to submit difficult search cases with synthetic data.
- **Hyprland** — Separate Omarchy settings from compositor support. Package for Arch and document a clean uninstall, including removal of indexed data.
- **Wider Linux** — Add desktop adapters as users request them. Document which actions are available on each compositor. Preserve useful offline search even where window control is limited.
- **Community** — Publish small example providers and a stable SDK once external authors can build against it. Consider a catalog only when maintenance and review are practical.

An open-source local core is the preferred starting model. Optional paid sync, shared workflows or managed private extensions are later business experiments. Keep search, ranking and local project switching available without an account. TinySpot is available under the [MIT license](../LICENSE).
