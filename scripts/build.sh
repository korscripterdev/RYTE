#!/usr/bin/env bash
# Builds RYTE on macOS/Linux with CMake + Ninja.
#   ./scripts/build.sh [debug|release|macos-universal] [Qt prefix]
# release builds for this Mac; macos-universal requires a Qt SDK with both architectures.
set -euo pipefail
PRESET="${1:-release}"
QT_DIR="${2:-${QT_ROOT_DIR:-}}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ARGS=(--preset "$PRESET" -S "$ROOT")
if [[ -n "$QT_DIR" ]]; then
	if [[ ! -d "$QT_DIR" ]]; then
		echo "Qt directory does not exist: $QT_DIR" >&2
		echo "Use an installed Qt prefix, or omit it to use the system Qt." >&2
		exit 1
	fi
	ARGS+=("-DCMAKE_PREFIX_PATH=$QT_DIR")
fi
# "cmake --build --preset" reads CMakePresets.json from the current folder.
cd "$ROOT"
cmake "${ARGS[@]}"
cmake --build --preset "$PRESET"
echo "Built into $ROOT/build/$(uname -s)/$PRESET"
