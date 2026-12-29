<p align="center">
  <img src="docs/assets/tinyspot.svg" width="96" height="96" alt="">
</p>

<h1 align="center">TinySpot</h1>

<p align="center">A native, keyboard-first launcher for Omarchy and Hyprland.</p>

<p align="center">
  <strong><a href="#build-and-run">Install</a> ·
  <a href="#shortcuts">Shortcuts</a> ·
  <a href="docs/FEATURES.md">Docs</a> ·
  <a href="https://github.com/code-sharad/tinyspot/issues/new/choose">Support</a></strong>
</p>

<p align="center">
  <a href="https://github.com/code-sharad/tinyspot/actions/workflows/ci.yml"><img src="https://github.com/code-sharad/tinyspot/actions/workflows/ci.yml/badge.svg?branch=main" alt="Build status"></a>
  <img src="https://img.shields.io/badge/Linux-Wayland-8bbcff?logo=linux&amp;logoColor=white" alt="Linux · Wayland">
  <img src="https://img.shields.io/badge/C%2B%2B-20-a5b4fc?logo=cplusplus&amp;logoColor=white" alt="C++20">
  <img src="https://img.shields.io/badge/Qt-6-86d4a0?logo=qt&amp;logoColor=white" alt="Qt 6">
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-f7b989" alt="MIT license"></a>
</p>

![TinySpot’s translucent dark launcher with Chromium selected over a dark abstract light-trail wallpaper](docs/assets/tinyspot-dark.webp)

TinySpot stays in the background until you need it. Type a few letters to focus an open window, launch an app or find a file. Press **Ctrl+K** to see what else you can do with the selected result.

*The screenshot previews the new interface in development. See the [roadmap](docs/ROADMAP.md).*

## Build and run

Use an Omarchy or Arch Linux desktop running Hyprland. Omarchy-specific controls depend on the corresponding Omarchy tools.

### Install with one command

Paste this into a terminal:

```bash
curl -fsSL https://raw.githubusercontent.com/code-sharad/tinyspot/main/install.sh | bash
```

The installer installs missing Arch dependencies, clones TinySpot into `~/.local/share/tinyspot`, builds a Release binary and runs the offscreen tests. On Omarchy setups with `~/.config/hypr/bindings.lua` and `autostart.lua`, it backs up both files, binds **Alt+Space** only when that shortcut is free, adds TinySpot to autostart, reloads Hyprland and starts the launcher. It also installs a **TinySpot** app launcher entry (`.desktop` + icon) so the launcher is always reachable without a shortcut. On the first open, a three-step **Welcome Guide** introduces features, lets you choose sources, test or change the shortcut, and toggle launch at login. Re-running the command updates the checkout and rebuilds while respecting a disabled launch-at-login choice.

<details>
<summary>Skip automatic Hyprland setup</summary>

```bash
curl -fsSL https://raw.githubusercontent.com/code-sharad/tinyspot/main/install.sh | bash -s -- --no-hyprland
```

</details>

### Install manually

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

`./build/tinyspot open` starts the hidden daemon when needed and opens TinySpot (or the first-run Welcome Guide). `./build/tinyspot onboarding` replays the Welcome Guide at any time; it is also available under **Settings → General → Welcome Guide → Show Again**.

To explore with sample data, use `./build/tinyspot serve --sample` in place of the live server. Add `--no-tray` to hide the tray icon.

<details>
<summary><strong>Bind Alt+Space and start at login</strong></summary>


The one-command installer sets this up automatically. For a manual install, or to skip automatic setup, run `realpath build/tinyspot` and substitute its output for the example path in both files.

```lua
-- ~/.config/hypr/bindings.lua
o.rebind("ALT + SPACE", "TinySpot", "/absolute/path/to/tinyspot/build/tinyspot toggle")

-- ~/.config/hypr/autostart.lua
o.launch_on_start("/absolute/path/to/tinyspot/build/tinyspot serve --start-hidden")
```

The one-command installer checks whether **Alt+Space** is already bound to another application and leaves that binding untouched; in that case open TinySpot from the app launcher or `tinyspot open` and pick a shortcut in the Welcome Guide. The manual snippet above uses `o.rebind`, which replaces an existing **Alt+Space** binding, including dictation on some setups—choose another free combination to keep it. **Super+Space** stays available for the Omarchy menu. Reload Hyprland for the binding to take effect. Autostart applies at the next login.

</details>

## Shortcuts

| Keys | Action |
| --- | --- |
| ↑ / ↓ or Ctrl+P / Ctrl+N | Move through results |
| Enter | Run the selected action |
| Ctrl+K | Show other actions for this result |
| Ctrl+, | Open Settings |
| Ctrl+Shift+P | Toggle previews in file or clipboard search |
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
| `cb meeting` | Omarchy clipboard history, if enabled (including image/text previews) |
| `gg wayland` | Google search, if enabled |

Change prefixes, indexed folders and browser sources in **Settings**. Under **Appearance**, choose the default **TinySpot** theme (Light/Dark/System) or pick Follow Omarchy, a built-in preset or an installed Omarchy theme from miniature previews, switch between **Frosted Glass** and **Solid** surfaces, adjust corner rounding and display options, or reset appearance independently. Use the footer’s **Options** button to open Settings or jump to a search mode. [Palette and Settings design](docs/TINYCAST-UI.md)

<details>
<summary>See Settings in dark mode</summary>

![Dark Settings panel with browser selection and bookmark search preferences](docs/assets/settings-dark.png)

</details>

## Link a worktree

Working on two branches of Atlas? Type `atl`, select `fix-login` and press **Enter** to focus its editor. Press **Ctrl+K** on the same result to switch to its terminal.

First, register each checkout with the running server and find its window addresses.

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

- File search indexes names in local folders. Dedicated file and clipboard search can preview the selected item locally; thumbnails and text excerpts share one bounded in-memory budget, are never logged, and clear on hide, dismiss, lock, disable, or clearing clipboard memory. Bookmark search reads enabled browser profiles locally. By default, bookmarks appear only in bookmark mode.
- Clipboard search is off by default. When enabled, it reads Omarchy's existing history on demand; clipboard image previews use the same bounded thumbnail pipe and clipboard text is previewed from memory only, never written to a temp file.
- Google search is off by default. Enabling it also enables suggestions by default, which send partial queries in Google mode to Google as you type. You can turn suggestions off separately.
- Settings and worktree registrations live under `~/.config/tinyspot/`. Adaptive ranking records usage in `~/.local/state/tinyspot/usage.json`. Both locations respect XDG overrides.

## Troubleshooting

If the shortcut does nothing, open **TinySpot** from your app launcher, run `./build/tinyspot open`, or choose a shortcut in Settings → General → Welcome Guide → **Show Again**. `--no-hyprland` and custom setups without the desktop entry can use `./build/tinyspot onboarding` directly. Run `./build/tinyspot status` in the same session; if the server is offline, start it with `serve --start-hidden`. Use `refresh` to reload sources, `stats` for timings and `quit` to stop the server.

<details>
<summary>Memory use and rendering measurements</summary>

An earlier hidden live session with the tray enabled used **29.7 MiB PSS**; preview follow-up same-session comparisons stayed under the **40 MiB** target with no private-memory regression (file previews added ~0.55 MiB PSS fresh; clipboard previews added none in private working set). A separate offscreen sample run measured **0.12 ms median** to Qt's `frameSwapped` signal. That timing is an internal rendering proxy and excludes compositor presentation. See the [measurements and methodology](docs/PERFORMANCE.md).

</details>

## Project and community

- [Feature guide](docs/FEATURES.md) · [Architecture](docs/ARCHITECTURE.md) · [Roadmap](docs/ROADMAP.md) · [Changelog](CHANGELOG.md)
- [Contribute](CONTRIBUTING.md) · [Report a bug or suggest a feature](https://github.com/code-sharad/tinyspot/issues/new/choose) · [Report a security issue privately](SECURITY.md)

TinySpot is released under the [MIT license](LICENSE). Thanks to the Omarchy, Hyprland, Qt and KDE layer-shell-qt communities for the desktop and toolkit foundations.
