#!/bin/sh
exec clang -DUI_LINUX_HAS_WGPU=1 "$@"
