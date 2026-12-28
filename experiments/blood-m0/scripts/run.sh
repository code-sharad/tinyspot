#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WGPU_LIB="${WGPU_DIR:-$HOME/.local/blood/wgpu}/lib"
BIN="$ROOT/omarchy-launcher"

if [[ ! -x "$BIN" ]]; then
    "$ROOT/scripts/build.sh"
fi

if [[ -d "$WGPU_LIB" ]]; then
    export LD_LIBRARY_PATH="$WGPU_LIB${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi

exec "$BIN" "$@"
