#!/usr/bin/env bash
# Install TinySpot on Arch Linux / Omarchy with Hyprland.
#
# One-command install:
#   curl -fsSL https://raw.githubusercontent.com/code-sharad/tinyspot/main/install.sh | bash
#
# Local checkout:
#   ./install.sh
set -euo pipefail

REPO_URL="${TINYSPOT_REPO_URL:-https://github.com/code-sharad/tinyspot.git}"
INSTALL_DIR="${TINYSPOT_DIR:-${XDG_DATA_HOME:-$HOME/.local/share}/tinyspot}"
PACKAGES=(
    base-devel
    git
    cmake
    qt6-base
    qt6-declarative
    qt6-wayland
    layer-shell-qt
    sqlite
    xdg-utils
)

say() { printf '==> %s\n' "$*"; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

usage() {
    cat <<'EOF'
Usage: install.sh [--no-hyprland]

Installs TinySpot's Arch dependencies, clones or updates the repository, builds
a Release binary and runs the offscreen tests. On Omarchy setups with Lua
Hyprland configuration, it also binds Alt+Space when free, adds TinySpot to
autostart, reloads Hyprland and starts the launcher. It installs a TinySpot app
launcher entry and icon; the Welcome Guide opens on first use.

Options:
  --no-hyprland  Do not edit Hyprland configuration or start TinySpot.
  -h, --help     Show this help.
EOF
}

OPT_NO_HYPRLAND=0
while (($#)); do
    case "$1" in
        --no-hyprland) OPT_NO_HYPRLAND=1 ;;
        -h|--help) usage; exit 0 ;;
        *) die "unknown option '$1' (try --help)" ;;
    esac
    shift
done

if (($EUID == 0)); then
    die "Run install.sh as your normal user, not root. It will call sudo when needed."
fi

if ! command -v pacman >/dev/null 2>&1; then
    die "This installer supports Arch Linux and Omarchy (pacman not found). See README.md for manual instructions."
fi

missing=()
for pkg in "${PACKAGES[@]}"; do
    if ! pacman -Qq "$pkg" >/dev/null 2>&1; then
        missing+=("$pkg")
    fi
done

if ((${#missing[@]})); then
    say "Installing missing Arch packages: ${missing[*]}"
    if command -v sudo >/dev/null 2>&1; then
        sudo pacman -Syu --needed --noconfirm "${missing[@]}"
    else
        die "sudo is required to install: ${missing[*]}"
    fi
else
    say "Arch dependencies are already installed."
fi

# Use the checkout containing this script when run locally; otherwise clone or
# update the install directory.
SOURCE_DIR=""
if [[ -n "${BASH_SOURCE[0]:-}" && -f "${BASH_SOURCE[0]}" ]]; then
    script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    if [[ -f "$script_dir/CMakeLists.txt" && -x "$script_dir/bin/test" ]]; then
        SOURCE_DIR="$script_dir"
    fi
fi

if [[ -z "$SOURCE_DIR" ]]; then
    if [[ -d "$INSTALL_DIR/.git" ]]; then
        say "Updating TinySpot in $INSTALL_DIR"
        git -C "$INSTALL_DIR" pull --ff-only || die "Could not update $INSTALL_DIR. Check for local changes with 'git -C \"$INSTALL_DIR\" status'."
    elif [[ -e "$INSTALL_DIR" ]]; then
        die "$INSTALL_DIR exists but is not a TinySpot git checkout. Set TINYSPOT_DIR to another path."
    else
        say "Cloning TinySpot into $INSTALL_DIR"
        mkdir -p "$(dirname "$INSTALL_DIR")"
        git clone "$REPO_URL" "$INSTALL_DIR" || die "Could not clone $REPO_URL"
    fi
    SOURCE_DIR="$INSTALL_DIR"
else
    say "Building local checkout in $SOURCE_DIR"
fi

say "Building TinySpot and running the offscreen tests..."
"$SOURCE_DIR/bin/test"

BIN_PATH="$(realpath "$SOURCE_DIR/build/tinyspot")"

lua_escape() {
    local value="$1"
    value="${value//\\/\\\\}"
    value="${value//\"/\\\"}"
    printf '%s' "$value"
}

desktop_exec_quote() {
    local value="$1"
    value="${value//\\/\\\\}"
    value="${value//\"/\\\"}"
    value="${value//\`/\\\`}"
    value="${value//\$/\\\$}"
    printf '"%s"' "$value"
}

install_desktop_entry() {
    local apps_dir="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
    local icon_dir="${XDG_DATA_HOME:-$HOME/.local/share}/icons/hicolor/scalable/apps"
    mkdir -p "$apps_dir" "$icon_dir"
    if [[ -f "$SOURCE_DIR/assets/tinyspot.svg" ]]; then
        cp -f -- "$SOURCE_DIR/assets/tinyspot.svg" "$icon_dir/tinyspot.svg"
    fi
    local exec_line
    exec_line="$(desktop_exec_quote "$BIN_PATH") open"
    cat > "$apps_dir/tinyspot.desktop" <<EOF
[Desktop Entry]
Version=1.0
Type=Application
Name=TinySpot
Comment=Fast keyboard launcher and command palette
Exec=$exec_line
Icon=tinyspot
Terminal=false
Categories=Utility;
StartupNotify=false
EOF
    chmod 0644 "$apps_dir/tinyspot.desktop"
    if command -v update-desktop-database >/dev/null 2>&1; then
        update-desktop-database "$apps_dir" >/dev/null 2>&1 || true
    fi
    say "Installed app launcher entry: TinySpot ($apps_dir/tinyspot.desktop)"
}

alt_space_owner() {
    local line left owner
    if command -v omarchy >/dev/null 2>&1; then
        while IFS= read -r line; do
            [[ "$line" == *"→"* ]] || continue
            left="${line%%→*}"
            owner="${line#*→}"
            left="$(printf '%s' "$left" | xargs)"
            owner="$(printf '%s' "$owner" | xargs)"
            if [[ "$left" == "ALT + SPACE" || "$left" == "ALT+SPACE" ]]; then
                if [[ -n "$owner" && "$owner" != "TinySpot" ]]; then
                    printf '%s' "$owner"
                    return 0
                fi
            fi
        done < <(omarchy menu keybindings --print 2>/dev/null || true)
    fi
    local hypr_dir="${XDG_CONFIG_HOME:-$HOME/.config}/hypr"
    local f combo label
    for f in "$hypr_dir"/*.lua; do
        [[ -f "$f" ]] || continue
        while IFS= read -r line; do
            [[ "$line" =~ ^[[:space:]]*-- ]] && continue
            if [[ "$line" =~ (o|hl)\.(re)?bind\([[:space:]]*\"([^\"]+)\"[[:space:]]*,[[:space:]]*\"([^\"]+)\" ]]; then
                combo="${BASH_REMATCH[3]}"
                label="${BASH_REMATCH[4]}"
                if [[ "$combo" == "ALT + SPACE" && "$label" != "TinySpot" ]]; then
                    printf '%s' "${label:-another shortcut}"
                    return 0
                fi
            elif [[ "$line" == *'bind("ALT + SPACE"'* && "$line" != *'"TinySpot"'* ]]; then
                printf '%s' "another shortcut"
                return 0
            fi
        done < "$f"
    done
    return 0
}

HYPRLAND_CHANGED=0
HYPRLAND_CONFIGURED=0
SHORTCUT_CONFLICT=""

append_lua_config() {
    local file="$1"
    local marker="$2"
    local line="$3"

    if grep -Fq -- "$marker" "$file"; then
        say "Already configured in $file"
        return 0
    fi

    local backup="${file}.bak.tinyspot.$(date +%Y%m%d-%H%M%S)"
    cp -p -- "$file" "$backup"
    if [[ -s "$file" ]]; then
        if [[ -n "$(tail -c 1 -- "$file")" ]]; then
            printf '\n' >> "$file"
        fi
        printf '\n' >> "$file"
    fi
    printf '%s\n%s\n' '-- Added by TinySpot install.sh' "$line" >> "$file"
    HYPRLAND_CHANGED=1
    say "Updated $file (backup: $backup)"
}

start_daemon() {
    if "$BIN_PATH" status >/dev/null 2>&1; then
        say "TinySpot is already running."
        return 0
    fi

    say "Starting TinySpot in the background..."
    # Prefer a transient user service so the daemon lives outside the invoking
    # shell's process/cgroup lifetime (terminal teardown and agent shells reap
    # nohup'd children when their scope exits).
    local launched_systemd=0
    if command -v systemd-run >/dev/null 2>&1 && systemctl --user show-environment >/dev/null 2>&1; then
        systemctl --user stop tinyspot.service >/dev/null 2>&1 || true
        if systemd-run --user --unit=tinyspot --collect --service-type=simple \
            --property=Restart=on-failure --property=RestartSec=1 \
            --description="TinySpot launcher daemon" \
            "$BIN_PATH" serve --start-hidden >/dev/null 2>&1; then
            launched_systemd=1
        fi
    fi
    if (( ! launched_systemd )); then
        nohup "$BIN_PATH" serve --start-hidden </dev/null >/dev/null 2>&1 &
        disown 2>/dev/null || true
    fi

    local i
    for ((i = 0; i < 20; i++)); do
        if "$BIN_PATH" status >/dev/null 2>&1; then
            if [[ -n "${SHORTCUT_CONFLICT:-}" ]]; then
                say "TinySpot is ready. Open it from your app launcher or run '$BIN_PATH open'."
            else
                say "TinySpot is ready. Press Alt+Space or click TinySpot in your app launcher."
            fi
            return 0
        fi
        sleep 0.25
    done
    say "TinySpot did not respond yet; run '$BIN_PATH status' or start it manually."
}

setup_hyprland() {
    local hypr_dir="${XDG_CONFIG_HOME:-$HOME/.config}/hypr"
    local bindings="$hypr_dir/bindings.lua"
    local autostart="$hypr_dir/autostart.lua"
    local escaped_bin
    escaped_bin="$(lua_escape "$BIN_PATH")"

    if [[ -f "$bindings" ]]; then
        HYPRLAND_CONFIGURED=1
        local alt_owner=""
        alt_owner="$(alt_space_owner)"
        if [[ -n "$alt_owner" ]]; then
            SHORTCUT_CONFLICT="$alt_owner"
            say "Alt+Space is already used by $alt_owner; leaving that binding untouched."
            say "Open TinySpot from your app launcher (or run '$BIN_PATH open') and choose a shortcut in the Welcome Guide."
        else
            append_lua_config "$bindings" \
                'o.rebind("ALT + SPACE", "TinySpot"' \
                "o.rebind(\"ALT + SPACE\", \"TinySpot\", \"$escaped_bin toggle\")"
        fi
    fi

    if [[ -f "$autostart" ]]; then
        HYPRLAND_CONFIGURED=1
        if grep -Fq -- '-- TinySpot launch at login disabled' "$autostart"; then
            say "Launch at login is disabled in your TinySpot Welcome Guide setting; leaving it off."
        else
            append_lua_config "$autostart" \
                "o.launch_on_start(\"$escaped_bin serve --start-hidden\")" \
                "o.launch_on_start(\"$escaped_bin serve --start-hidden\")"
        fi
    fi

    if ((!HYPRLAND_CONFIGURED)); then
        say "No Omarchy Lua Hyprland config found under $hypr_dir; skipping shortcut setup."
        printf '    Bind:      %s toggle\n' "$BIN_PATH"
        printf '    Autostart: %s serve --start-hidden\n' "$BIN_PATH"
    fi

    if ((HYPRLAND_CHANGED)) && command -v hyprctl >/dev/null 2>&1 && [[ -n "${HYPRLAND_INSTANCE_SIGNATURE:-}" ]]; then
        if hyprctl reload >/dev/null 2>&1; then
            say "Reloaded Hyprland configuration."
        else
            say "Could not reload Hyprland automatically; reload it to apply the new binding."
        fi
    fi

    if [[ -n "${WAYLAND_DISPLAY:-}" ]]; then
        start_daemon
    else
        say "Start TinySpot from a Hyprland session with:"
        printf '    %s serve --start-hidden\n' "$BIN_PATH"
    fi
}

install_desktop_entry

if ((OPT_NO_HYPRLAND)); then
    say "Skipping Hyprland shortcut setup."
    printf '    Start:  %s serve --start-hidden\n' "$BIN_PATH"
    printf '    Open:   %s open\n' "$BIN_PATH"
    printf '    Guide:  %s onboarding\n' "$BIN_PATH"
else
    setup_hyprland
fi

printf '\n'
say "Done. Binary: $BIN_PATH"
say "App launcher: TinySpot (or run '$BIN_PATH open')"
if [[ -n "$SHORTCUT_CONFLICT" ]]; then
    say "Shortcut note: Alt+Space remains bound to $SHORTCUT_CONFLICT; pick a TinySpot shortcut in the Welcome Guide."
fi
