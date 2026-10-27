#!/usr/bin/env bash
# Builds RYTE on macOS/Linux with CMake + Ninja.
#   ./scripts/build.sh [debug|release|macos-universal] [path/to/Qt/6.x/macos]
set -euo pipefail
PRESET="${1:-release}"
QT_DIR="${2:-${QT_ROOT_DIR:-}}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ARGS=()
if [[ -n "$QT_DIR" ]]; then ARGS+=("-DCMAKE_PREFIX_PATH=$QT_DIR"); fi
# "cmake --build --preset" reads CMakePresets.json from the current folder.
cd "$ROOT"
cmake --preset "$PRESET" -S "$ROOT" "${ARGS[@]}"
cmake --build --preset "$PRESET"
echo "Built into $ROOT/build/$(uname -s)/$PRESET"
