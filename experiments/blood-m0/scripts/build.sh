#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BLOOD_HOME="${BLOOD_HOME:-$HOME/.local/blood}"
BLOOD_VERSION="${BLOOD_VERSION:-0.0.24}"
BLOOD_BIN="$BLOOD_HOME/$BLOOD_VERSION/blood"
CLANG_DIR="${CLANG_DIR:-$BLOOD_HOME/clang23}"
WGPU_DIR="${WGPU_DIR:-$BLOOD_HOME/wgpu}"
BLOOD_CACHE="${BLOOD_CACHE:-$HOME/.cache/blood}"
OUT="${1:-omarchy-launcher}"
MODE="${BLOOD_BUILD_MODE:-}"

if [[ ! -x "$BLOOD_BIN" ]]; then
    echo "error: Blood $BLOOD_VERSION not found at $BLOOD_BIN" >&2
    exit 1
fi

export PATH="$BLOOD_HOME/$BLOOD_VERSION:$PATH"

run_blood() {
    if [[ ! -f "$ROOT/package.lock" ]]; then
        blood pkg lock
    fi
    blood check
    if [[ "$MODE" == "dev" ]]; then
        blood build --dev -o "$OUT"
    else
        blood build -o "$OUT"
    fi
}

# Expose user-local Clang 23 and wgpu-native headers/libs at the system paths
# Blood expects inside an isolated Bubblewrap mount namespace. No system files
# are modified.
if [[ -z "${OMARCHY_LAUNCHER_IN_ENV:-}" && -d "$CLANG_DIR" && -d "$WGPU_DIR" && ! -e /usr/local/include/webgpu/wgpu.h ]] && command -v bwrap >/dev/null 2>&1; then
    mkdir -p "$BLOOD_CACHE"
    exec bwrap --die-with-parent --ro-bind / / --dev /dev --proc /proc --tmpfs /tmp \
        --bind "$ROOT" "$ROOT" \
        --bind "$BLOOD_CACHE" "$BLOOD_CACHE" \
        --ro-bind "$CLANG_DIR/usr/bin" /usr/local/bin \
        --ro-bind "$WGPU_DIR/include" /usr/local/include \
        --ro-bind "$WGPU_DIR/lib" /usr/local/lib \
        --setenv PATH "/usr/local/bin:$PATH" \
        --setenv OMARCHY_LAUNCHER_IN_ENV 1 \
        --setenv LD_LIBRARY_PATH "$CLANG_DIR/usr/lib:/usr/local/lib" \
        --setenv BLOOD_CC "$ROOT/scripts/cc-wrapper.sh" \
        --chdir "$ROOT" \
        "$ROOT/scripts/build.sh" "$OUT"
fi

cd "$ROOT"
run_blood
echo "built: $ROOT/$OUT"
