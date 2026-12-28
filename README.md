# TinySpot

[![CI](https://github.com/code-sharad/tinyspot/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/code-sharad/tinyspot/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

A keyboard-first launcher for **Omarchy and Hyprland**. Switch to an open window, find a file or jump to the editor for a specific Git branch.

![TinySpot in dark mode on a blurred blue and violet desktop, showing two Atlas worktrees, open windows and system controls](docs/assets/tinyspot-dark.png)

[Build and run](#build-and-run) · [Shortcuts](#shortcuts) · [Worktrees](#link-a-worktree) · [Privacy](#privacy) · [Contributing](CONTRIBUTING.md)

## Pick up where you left off

Have two branches of the same project open? Type `atl` to see both Atlas worktrees, their branches and workspaces. Select `fix-login` and press **Enter** to focus its linked editor. Use **Ctrl+K** to reach the terminal for that same branch.

TinySpot runs as a resident Wayland panel built with C++20, Qt Quick and layer-shell-qt. It can also focus existing apps, open bookmarks, evaluate expressions and run selected Omarchy controls.

**Early development.** Worktree links are manual and last for the session. Automatic discovery, broader desktop testing and Arch packaging are on the [roadmap](docs/ROADMAP.md).

## Build and run

Use an Omarchy or Arch Linux desktop running Hyprland. Omarchy-specific controls depend on the corresponding Omarchy tools.

```bash
sudo pacman -Syu --needed base-devel git cmake qt6-base qt6-declarative qt6-wayland layer-shell-qt sqlite xdg-utils
git clone https://github.com/code-sharad/tinyspot.git
cd tinyspot
./bin/test
```

This builds a Release binary and runs the offscreen tests. Start the launcher from a terminal in your Wayland session.

```bash
./build/tinyspot serve --start-hidden
```

Leave that process running. Click the tray icon or run the following from a second terminal in the same directory.

```bash
./build/tinyspot toggle
```

For the sample results pictured above, use `./build/tinyspot serve --sample` in place of the live server. Add `--no-tray` to hide the tray icon.

### Bind a shortcut and start at login

On Omarchy installations with Lua configuration, run `realpath build/tinyspot` and substitute its output for the example path in both files.

```lua
-- ~/.config/hypr/bindings.lua
o.rebind("ALT + SPACE", "TinySpot", "/absolute/path/to/tinyspot/build/tinyspot toggle")

-- ~/.config/hypr/autostart.lua
o.launch_on_start("/absolute/path/to/tinyspot/build/tinyspot serve --start-hidden")
```

This replaces any existing **Alt+Space** binding, including dictation on some setups. Choose another combination to keep it. **Super+Space** stays available for the Omarchy menu. Reload Hyprland for the binding to take effect. Autostart applies at the next login.

## Shortcuts

| Keys | Action |
| --- | --- |
| ↑ / ↓ or Ctrl+P / Ctrl+N | Move through results |
| Enter | Run the selected action |
| Ctrl+K | Show other actions for this result |
| Ctrl+, | Open Settings |
| Ctrl+Backspace / Ctrl+U | Delete a word / clear the query |
| Esc | Go back or dismiss the launcher |

### Try a search

| Type | Find |
| --- | --- |
| `firefox` | An open window or installed app |
| `(24 + 6) * 3` | The result, 90 |
| `f invoice` | Matching filenames in indexed folders |
| `br docs` | Bookmarks in enabled browser profiles |
| `em rocket` | An emoji to copy |
| `cb meeting` | Omarchy clipboard history, if enabled |
| `gg wayland` | Google search, if enabled |

Change prefixes, indexed folders and browser sources in **Settings**. Under **Appearance**, follow your Omarchy theme or choose a preset, adjust corner rounding and switch to compact rows.

<details>
<summary>See Settings in dark mode</summary>

![Dark Settings panel with browser selection and bookmark search preferences](docs/assets/settings-dark.png)

</details>

## Link a worktree

With the live server running, register a Git checkout and list your Hyprland windows.

```bash
./build/tinyspot register-worktree "$HOME/Work/atlas-fix-login" Atlas
hyprctl clients
```

Replace the example addresses with the editor and terminal window addresses from Hyprland, including the `0x` prefix.

```bash
./build/tinyspot link-worktree "$HOME/Work/atlas-fix-login" editor 0x1234
./build/tinyspot link-worktree "$HOME/Work/atlas-fix-login" terminal 0x5678
```

Registrations persist across restarts. Link the windows again after restarting the server. To remove one link, run `./build/tinyspot unlink-worktree "$HOME/Work/atlas-fix-login" terminal`.

## Privacy

- File search indexes names in local folders. Bookmark search reads enabled browser profiles locally. By default, bookmarks appear only in bookmark mode.
- Clipboard search is off by default. When enabled, it reads Omarchy's existing history on demand.
- Google search is off by default. Enabling it also enables suggestions by default, which send partial queries in Google mode to Google as you type. You can turn suggestions off separately.
- Settings and worktree registrations live under `~/.config/tinyspot/`. Adaptive ranking records usage in `~/.local/state/tinyspot/usage.json`. Both locations respect XDG overrides.

## Diagnostics and performance

If the shortcut does nothing, run `./build/tinyspot status` in the same session. If the server is offline, start it with `serve --start-hidden`. Use `refresh` to reload sources, `stats` for timings and `quit` to stop the server.

A hidden live session with the tray enabled used **29.7 MiB PSS** on the test machine. A separate offscreen sample run measured **0.12 ms median** to Qt's `frameSwapped` signal. That timing is an internal rendering proxy and excludes compositor presentation. See the [measurements and methodology](docs/PERFORMANCE.md).

## Project and community

- [Feature guide](docs/FEATURES.md) · [Architecture](docs/ARCHITECTURE.md) · [Roadmap](docs/ROADMAP.md) · [Changelog](CHANGELOG.md)
- [Contribute](CONTRIBUTING.md) · [Report a bug or suggest a feature](https://github.com/code-sharad/tinyspot/issues/new/choose) · [Report a security issue privately](SECURITY.md)

TinySpot is released under the [MIT license](LICENSE). Thanks to the Omarchy, Hyprland, Qt and KDE layer-shell-qt communities for the desktop and toolkit foundations.
