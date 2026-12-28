#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$ROOT/omarchy-launcher"
WGPU_LIB="${WGPU_DIR:-$HOME/.local/blood/wgpu}/lib"
RENDERER="${1:-gles2}" # gles2 or pixman
DRM_DEV="${WLR_RENDER_DRM_DEVICE:-/dev/dri/renderD128}"

if [[ ! -x "$BIN" ]]; then
    "$ROOT/scripts/build.sh"
fi

TMP="$(mktemp -d /tmp/omarchy-launcher-sway.XXXXXXXX)"
SWAY_PID=""
cleanup() {
    if [[ -n "$SWAY_PID" ]]; then
        kill "$SWAY_PID" 2>/dev/null || true
        wait "$SWAY_PID" 2>/dev/null || true
    fi
    rm -rf "$TMP"
}
trap cleanup EXIT

export XDG_RUNTIME_DIR="$TMP/runtime"
export XDG_CONFIG_HOME="$TMP/config"
export XDG_CACHE_HOME="$TMP/cache"
mkdir -pm 700 "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME"
unset DISPLAY WAYLAND_DISPLAY SWAYSOCK

printf 'output * mode 1280x720\nxwayland disable\n' > "$TMP/sway.conf"

if [[ "$RENDERER" == "gles2" ]]; then
    WLR_BACKENDS=headless WLR_RENDERER=gles2 WLR_RENDER_DRM_DEVICE="$DRM_DEV" WLR_LIBINPUT_NO_DEVICES=1 \
        sway -c "$TMP/sway.conf" >"$TMP/sway.log" 2>&1 &
else
    WLR_BACKENDS=headless WLR_RENDERER="$RENDERER" WLR_LIBINPUT_NO_DEVICES=1 \
        sway -c "$TMP/sway.conf" >"$TMP/sway.log" 2>&1 &
fi
SWAY_PID=$!

for _ in $(seq 1 50); do
    SOCK="$(find "$XDG_RUNTIME_DIR" -maxdepth 1 -name 'wayland-*' -type s -printf '%f\n' | head -1 || true)"
    if [[ -n "$SOCK" ]]; then
        export WAYLAND_DISPLAY="$SOCK"
        break
    fi
    sleep 0.1
done

if [[ -z "${WAYLAND_DISPLAY:-}" ]]; then
    echo "error: sway failed to start" >&2
    tail -30 "$TMP/sway.log" >&2 || true
    exit 1
fi

if [[ -d "$WGPU_LIB" ]]; then
    export LD_LIBRARY_PATH="$WGPU_LIB${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi

echo "=== probe ($RENDERER on $WAYLAND_DISPLAY) ==="
set +e
WAYLAND_DEBUG=client timeout 15 "$BIN" probe >"$TMP/probe.out" 2>"$TMP/client.log"
PROBE_RC=$?
set -e
echo "probe exit: $PROBE_RC"
grep -E 'get_layer_surface|set_keyboard_interactivity|ack_configure|layer_surface.*destroy' "$TMP/client.log" | head -20 || true
if [[ "$PROBE_RC" -ne 0 ]]; then
    echo "--- stderr tail ---"
    tail -20 "$TMP/client.log"
fi
exit "$PROBE_RC"
