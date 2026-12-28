#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$ROOT/omarchy-launcher"
WGPU_LIB="${WGPU_DIR:-$HOME/.local/blood/wgpu}/lib"
MODE="${1:-hide}"      # hide or recreate
CYCLES="${2:-100}"
DRM_DEV="${WLR_RENDER_DRM_DEVICE:-/dev/dri/renderD128}"

if [[ ! -x "$BIN" ]]; then
    "$ROOT/scripts/build.sh"
fi

TMP="$(mktemp -d /tmp/omarchy-launcher-bench.XXXXXXXX)"
SWAY_PID=""
DAEMON_PID=""
cleanup() {
    if [[ -n "$DAEMON_PID" ]]; then
        kill "$DAEMON_PID" 2>/dev/null || true
        wait "$DAEMON_PID" 2>/dev/null || true
    fi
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
WLR_BACKENDS=headless WLR_RENDERER=gles2 WLR_RENDER_DRM_DEVICE="$DRM_DEV" WLR_LIBINPUT_NO_DEVICES=1 \
    sway -c "$TMP/sway.conf" >"$TMP/sway.log" 2>&1 &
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
    exit 1
fi

if [[ -d "$WGPU_LIB" ]]; then
    export LD_LIBRARY_PATH="$WGPU_LIB${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi

CTL_SOCK="$TMP/runtime/bench.sock"
"$BIN" serve --socket "$CTL_SOCK" --surface-mode "$MODE" --start-hidden >"$TMP/daemon.out" 2>"$TMP/daemon.log" &
DAEMON_PID=$!

for _ in $(seq 1 50); do
    if [[ -S "$CTL_SOCK" ]]; then
        break
    fi
    sleep 0.05
done

if [[ ! -S "$CTL_SOCK" ]]; then
    echo "error: daemon socket did not appear" >&2
    cat "$TMP/daemon.log" >&2 || true
    exit 1
fi

# Warmup (20 cycles)
for _ in $(seq 1 20); do
    "$BIN" show --socket "$CTL_SOCK" >/dev/null
    "$BIN" hide --socket "$CTL_SOCK" >/dev/null
done

# Measured cycles
START_NS=$(date +%s%N)
for _ in $(seq 1 "$CYCLES"); do
    "$BIN" show --socket "$CTL_SOCK" >/dev/null
    "$BIN" hide --socket "$CTL_SOCK" >/dev/null
done
END_NS=$(date +%s%N)
WALL_MS=$(( (END_NS - START_NS) / 1000000 ))

echo "=== mode=$MODE cycles=$CYCLES wall_ms=$WALL_MS ==="
"$BIN" stats --socket "$CTL_SOCK"
if [[ -r "/proc/$DAEMON_PID/smaps_rollup" ]]; then
    PSS_KB="$(awk '/^Pss:/ { print $2 }' "/proc/$DAEMON_PID/smaps_rollup")"
    echo "daemon_pss_kb=$PSS_KB (hidden after warm cycles)"
fi

"$BIN" quit --socket "$CTL_SOCK" >/dev/null || true
wait "$DAEMON_PID" || true
DAEMON_PID=""
echo "--- daemon.log ---"
cat "$TMP/daemon.log"
