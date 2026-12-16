#!/bin/bash
# Builds RYTE.app for distribution: Qt frameworks bundled, signed, optionally notarized, in a DMG.
#
#   scripts/package-macos.sh [--preset macos-universal|release] [--skip-build] [--qt <prefix>]
#
# Signing (all optional; without them the app gets an ad-hoc signature, which runs on this Mac but
# shows Gatekeeper's warning elsewhere):
#   RYTE_SIGN_IDENTITY   "Developer ID Application: Name (TEAMID)" from the login keychain
#   RYTE_NOTARY_PROFILE  a notarytool keychain profile, made once with
#                        xcrun notarytool store-credentials <profile> --apple-id … --team-id … --password <app-specific>
# Notarizing needs both; the DMG is then stapled so it opens without a network check.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PRESET="macos-universal"
SKIP_BUILD=0
QT_PREFIX="${QT_ROOT_DIR:-}"
while [ $# -gt 0 ]; do
	case "$1" in
		--preset) PRESET="$2"; shift 2 ;;
		--skip-build) SKIP_BUILD=1; shift ;;
		--qt) QT_PREFIX="$2"; shift 2 ;;
		-h|--help) sed -n '2,12p' "$0"; exit 0 ;;
		*) echo "unknown option: $1" >&2; exit 2 ;;
	esac
done

if [ -z "$QT_PREFIX" ]; then
	QT_PREFIX="$(dirname "$(dirname "$(command -v qmake6 || command -v qmake || echo /opt/homebrew/opt/qt/bin/qmake)")")"
fi
MACDEPLOYQT="$QT_PREFIX/bin/macdeployqt"
[ -x "$MACDEPLOYQT" ] || { echo "macdeployqt not found under $QT_PREFIX (pass --qt <prefix>)" >&2; exit 1; }

BUILD="$ROOT/build/Darwin/$PRESET"
BUILD_APP="$BUILD/RYTE.app"
DIST="$ROOT/dist"
APP="$DIST/macos-package/RYTE.app"
VERSION="$(sed -n 's/^[[:space:]]*VERSION \([0-9.]*\)$/\1/p' "$ROOT/CMakeLists.txt" | head -1)"
DMG="$DIST/RYTE-$VERSION-macOS.dmg"
IDENTITY="${RYTE_SIGN_IDENTITY:--}"
ENTITLEMENTS="$ROOT/resources/app/entitlements.plist"

step() { printf '\n== %s\n' "$*"; }

if [ "$SKIP_BUILD" = 0 ]; then
	step "Build ($PRESET)"
	cmake --preset "$PRESET" -DCMAKE_PREFIX_PATH="$QT_PREFIX"
	cmake --build --preset "$PRESET"
fi
[ -d "$BUILD_APP" ] || { echo "$BUILD_APP does not exist; build first or drop --skip-build" >&2; exit 1; }

# Deploy into a copy: rewriting Qt paths in the development bundle breaks later
# incremental builds and offscreen tests by mixing bundled and installed Qt.
rm -rf "$DIST/macos-package"
mkdir -p "$DIST/macos-package"
ditto "$BUILD_APP" "$APP"

EXTHOST="$APP/Contents/MacOS/ryte-exthost" # absent when built with -DRYTE_EXTENSION_HOST=OFF
step "Bundle Qt"
DEPLOY=("$MACDEPLOYQT" "$APP" -always-overwrite "-libpath=$QT_PREFIX/lib")
for helper in "$APP"/Contents/MacOS/ryte-*; do
	[ -f "$helper" ] && DEPLOY+=("-executable=$helper")
done
"${DEPLOY[@]}"

step "Sign (${IDENTITY/-/ad-hoc})"
SIGN=(codesign --force --timestamp --options runtime --sign "$IDENTITY")
if [ "$IDENTITY" = "-" ]; then
	SIGN=(codesign --force --sign -) # no timestamp server or hardened runtime for ad-hoc
fi
# Inside out: libraries and plug-ins, helper apps and frameworks, then the app itself.
find "$APP/Contents" -type f \( -name '*.dylib' -o -name '*.so' \) -print0 | xargs -0 -n 50 "${SIGN[@]}"
find "$APP/Contents" -depth -type d -name '*.app' ! -path "$APP" -print0 | while IFS= read -r -d '' helper; do
	"${SIGN[@]}" --entitlements "$ENTITLEMENTS" "$helper"
done
find "$APP/Contents/Frameworks" -depth -type d -name '*.framework' -print0 2>/dev/null | while IFS= read -r -d '' framework; do
	"${SIGN[@]}" "$framework"
done
if [ -f "$EXTHOST" ]; then
	"${SIGN[@]}" --entitlements "$ENTITLEMENTS" "$EXTHOST"
fi
# Ghidra's decompiler (F5 in the reversing workspace), absent with -DRYTE_DECOMPILER=OFF.
DECOMPILE="$APP/Contents/MacOS/ryte-decompile"
if [ -f "$DECOMPILE" ]; then
	"${SIGN[@]}" "$DECOMPILE"
fi
# The terminal edition (`ryte`), absent when Rust was not installed for the build.
CLI="$APP/Contents/Helpers/ryte"
if [ -f "$CLI" ]; then
	"${SIGN[@]}" "$CLI"
fi
"${SIGN[@]}" --entitlements "$ENTITLEMENTS" "$APP"
codesign --verify --deep --strict --verbose=1 "$APP"

step "Disk image"
rm -rf "$DIST/staging" "$DMG"
mkdir -p "$DIST/staging"
cp -R "$APP" "$DIST/staging/"
BG="$ROOT/resources/installer/dmg-background.png"
made=0
if command -v create-dmg >/dev/null && [ -f "$BG" ]; then
	# The RYTE-styled window; icon positions match scripts/generate_dmg_background.py.
	tiffutil -cathidpicheck "$BG" "${BG%.png}@2x.png" -out "$DIST/dmg-background.tiff" >/dev/null 2>&1 || cp "$BG" "$DIST/dmg-background.tiff"
	if create-dmg --volname "RYTE" --volicon "$ROOT/resources/app/ryte.icns" --background "$DIST/dmg-background.tiff" \
		--window-pos 200 120 --window-size 660 420 --icon-size 112 --text-size 12 \
		--icon "RYTE.app" 165 205 --hide-extension "RYTE.app" --app-drop-link 495 205 "$DMG" "$DIST/staging/" >/dev/null; then
		made=1
	fi
	rm -f "$DIST/dmg-background.tiff"
fi
if [ "$made" = 0 ]; then
	rm -f "$DMG"
	ln -s /Applications "$DIST/staging/Applications"
	hdiutil create -volname "RYTE" -srcfolder "$DIST/staging" -ov -format UDZO "$DMG" >/dev/null
fi
rm -rf "$DIST/staging"
if [ "$IDENTITY" != "-" ]; then
	codesign --force --timestamp --sign "$IDENTITY" "$DMG"
fi

if [ -n "${RYTE_NOTARY_PROFILE:-}" ] && [ "$IDENTITY" != "-" ]; then
	step "Notarize"
	xcrun notarytool submit "$DMG" --keychain-profile "$RYTE_NOTARY_PROFILE" --wait
	xcrun stapler staple "$DMG"
	spctl --assess --type open --context context:primary-signature --verbose "$DMG"
elif [ -n "${RYTE_NOTARY_PROFILE:-}" ]; then
	echo "RYTE_NOTARY_PROFILE is set but RYTE_SIGN_IDENTITY is not: notarizing needs a Developer ID signature" >&2
fi

step "Done"
echo "$DMG"
