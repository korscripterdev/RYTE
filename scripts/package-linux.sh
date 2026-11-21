#!/usr/bin/env bash
# Packages a Linux build of RYTE: dist/ryte_<version>_amd64.deb (Debian 12+, Ubuntu 22.04+) and a
# portable dist/RYTE-linux-x64.tar.gz. Qt is bundled, so only system libraries are needed.
#
# Usage: scripts/package-linux.sh <build dir> <Qt prefix>
#   e.g. scripts/package-linux.sh build/Linux/release "$QT_ROOT_DIR"
#
# Layout (installed to /opt/ryte):
#   RYTE               the desktop app            → /usr/bin/ryte-gui
#   bin/ryte           the terminal edition       → /usr/bin/ryte
#   ryte-exthost       runs JavaScript extensions
#   ryte-decompile     Ghidra decompiler (F5 when reversing), with decompiler/ and java/ beside it
#   lib/, plugins/     bundled Qt
set -euo pipefail

BUILD=${1:?build dir}
QT=${2:?Qt prefix}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VERSION=$(sed -n 's/^\s*VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt" | head -1)
DIST="$ROOT/dist"
STAGE="$DIST/stage-linux"
APP="$STAGE/opt/ryte"

step() { printf '\n== %s\n' "$*"; }
command -v patchelf >/dev/null || { echo "patchelf is needed (apt install patchelf)" >&2; exit 1; }

step "Stage RYTE $VERSION"
rm -rf "$STAGE"
mkdir -p "$APP/lib" "$APP/plugins" "$APP/bin"
cp "$BUILD/RYTE" "$APP/RYTE"
[ -f "$BUILD/ryte-exthost" ] && cp "$BUILD/ryte-exthost" "$APP/"
# Reversing: Ghidra's decompiler with its CPU specs, and the Java decompilers (CFR, Vineflower).
[ -f "$BUILD/ryte-decompile" ] && cp "$BUILD/ryte-decompile" "$APP/"
for dir in decompiler java; do
	[ -d "$BUILD/$dir" ] && cp -r "$BUILD/$dir" "$APP/"
done
if [ -f "$BUILD/bin/ryte" ]; then
	cp "$BUILD/bin/ryte" "$APP/bin/ryte"
else
	echo "warning: $BUILD/bin/ryte was not built (is Rust installed?); no terminal edition" >&2
fi

step "Bundle Qt plug-ins"
# platforminputcontexts: fcitx / ibus, so Korean, Japanese and Chinese input work.
for dir in platforms platformthemes platforminputcontexts xcbglintegrations wayland-shell-integration \
	wayland-decoration-client wayland-graphics-integration-client imageformats iconengines tls \
	multimedia sqldrivers egldeviceintegrations generic networkinformation; do
	[ -d "$QT/plugins/$dir" ] && cp -r "$QT/plugins/$dir" "$APP/plugins/"
done

step "Bundle Qt libraries"
# Every library from the Qt prefix that the programs or plug-ins load, repeated until no new ones.
copy_deps() {
	ldd "$1" 2>/dev/null | awk '/=> \// { print $3 }' | while read -r lib; do
		case "$lib" in
			"$QT"/*)
				name=$(basename "$lib")
				if [ ! -f "$APP/lib/$name" ]; then
					cp -L "$lib" "$APP/lib/$name"
					echo "$APP/lib/$name"
				fi
				;;
		esac
	done
}
export LD_LIBRARY_PATH="$QT/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
targets=("$APP/RYTE")
[ -f "$APP/ryte-exthost" ] && targets+=("$APP/ryte-exthost")
while IFS= read -r -d '' p; do targets+=("$p"); done < <(find "$APP/plugins" -name '*.so' -print0)
queue=("${targets[@]}")
while [ ${#queue[@]} -gt 0 ]; do
	next=()
	for t in "${queue[@]}"; do
		while IFS= read -r added; do next+=("$added"); done < <(copy_deps "$t")
	done
	queue=("${next[@]+"${next[@]}"}")
done
# ICU comes with Qt's own build and is loaded by name.
cp -L "$QT"/lib/libicu*.so.* "$APP/lib/" 2>/dev/null || true

step "Set library search paths"
patchelf --set-rpath '$ORIGIN/lib' "$APP/RYTE"
[ -f "$APP/ryte-exthost" ] && patchelf --set-rpath '$ORIGIN/lib' "$APP/ryte-exthost"
find "$APP/lib" -name '*.so*' -type f -exec patchelf --set-rpath '$ORIGIN' {} \;
find "$APP/plugins" -name '*.so' -type f -exec patchelf --set-rpath '$ORIGIN/../../lib' {} \;
cat > "$APP/qt.conf" <<'EOF'
[Paths]
Prefix = .
Plugins = plugins
EOF

step "Desktop entry and icon"
mkdir -p "$STAGE/usr/share/applications" "$STAGE/usr/share/icons/hicolor/256x256/apps" "$STAGE/usr/bin"
cp "$ROOT/resources/app/ryte.png" "$STAGE/usr/share/icons/hicolor/256x256/apps/ryte.png"
cat > "$STAGE/usr/share/applications/ryte.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=RYTE
GenericName=Code Editor
Comment=Fast native code editor
Exec=/opt/ryte/RYTE %F
Icon=ryte
Terminal=false
Categories=Development;TextEditor;IDE;
MimeType=application/x-ryte-project;application/x-ryte-ui;application/x-ryte-flow;application/x-ryte-pixel;application/x-ryte-pack;application/x-ryte-scene;application/x-ryte-video;application/x-ryte-scene3d;text/plain;text/x-c;text/x-c++;text/x-python;text/x-java;text/markdown;application/json;application/x-shellscript;
StartupWMClass=RYTE
EOF
# .ryproj projects and the other RYTE formats (.ryui, .ryflow, .rypix, .rypack, .ryscene, .ryvideo, .ryscene3d).
mkdir -p "$STAGE/usr/share/mime/packages"
cat > "$STAGE/usr/share/mime/packages/ryte.xml" <<'MIME'
<?xml version="1.0" encoding="UTF-8"?>
<mime-info xmlns="http://www.freedesktop.org/standards/shared-mime-info">
  <mime-type type="application/x-ryte-project">
    <comment>RYTE Project</comment>
    <sub-class-of type="application/json"/>
    <glob pattern="*.ryproj"/>
  </mime-type>
  <mime-type type="application/x-ryte-ui">
    <comment>RYTE UI Design</comment>
    <sub-class-of type="application/json"/>
    <glob pattern="*.ryui"/>
  </mime-type>
  <mime-type type="application/x-ryte-flow">
    <comment>RYTE Flow</comment>
    <sub-class-of type="application/json"/>
    <glob pattern="*.ryflow"/>
  </mime-type>
  <mime-type type="application/x-ryte-pixel">
    <comment>Pixel Studio Picture</comment>
    <sub-class-of type="application/json"/>
    <glob pattern="*.rypix"/>
  </mime-type>
  <mime-type type="application/x-ryte-pack">
    <comment>RYTE Project Pack</comment>
    <sub-class-of type="application/octet-stream"/>
    <glob pattern="*.rypack"/>
  </mime-type>
  <mime-type type="application/x-ryte-scene">
    <comment>RYTE Game Scene</comment>
    <sub-class-of type="application/json"/>
    <glob pattern="*.ryscene"/>
  </mime-type>
  <mime-type type="application/x-ryte-video">
    <comment>RYTE Video Project</comment>
    <sub-class-of type="application/json"/>
    <glob pattern="*.ryvideo"/>
  </mime-type>
  <mime-type type="application/x-ryte-scene3d">
    <comment>RYTE 3D Scene</comment>
    <sub-class-of type="application/json"/>
    <glob pattern="*.ryscene3d"/>
  </mime-type>
</mime-info>
MIME
ln -s /opt/ryte/bin/ryte "$STAGE/usr/bin/ryte"
ln -s /opt/ryte/RYTE "$STAGE/usr/bin/ryte-gui"

step "Debian package"
mkdir -p "$STAGE/DEBIAN"
SIZE=$(du -sk "$STAGE/opt" | cut -f1)
cat > "$STAGE/DEBIAN/control" <<EOF
Package: ryte
Version: $VERSION
Section: editors
Priority: optional
Architecture: amd64
Maintainer: korscripterdev <https://github.com/korscripterdev/RYTE>
Installed-Size: $SIZE
Depends: libc6 (>= 2.35), libstdc++6, libgl1, libegl1, libfontconfig1, libfreetype6, libdbus-1-3, libglib2.0-0, libxkbcommon0, libxkbcommon-x11-0, libx11-xcb1, libxcb1, libxcb-cursor0, libxcb-icccm4, libxcb-image0, libxcb-keysyms1, libxcb-randr0, libxcb-render-util0, libxcb-shape0, libxcb-xinerama0, libxcb-xkb1, libxcb-xfixes0, libxcb-sync1, libxcb-shm0, libxcb-render0
Recommends: git, xclip | wl-clipboard, libpulse0, libgstreamer-plugins-base1.0-0
Homepage: https://github.com/korscripterdev/RYTE
Description: Fast native code editor, with a keyboard-only terminal edition
 RYTE is a code editor and IDE written in C++ and Qt. The package also installs
 the `ryte` command: the same editor in the terminal, plus command-line tools.
 `ryte-gui` starts the desktop app.
EOF
cat > "$STAGE/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
command -v update-desktop-database >/dev/null && update-desktop-database -q /usr/share/applications || true
command -v update-mime-database >/dev/null && update-mime-database /usr/share/mime || true
command -v gtk-update-icon-cache >/dev/null && gtk-update-icon-cache -q /usr/share/icons/hicolor || true
EOF
chmod 755 "$STAGE/DEBIAN/postinst"
mkdir -p "$DIST"
dpkg-deb --root-owner-group --build "$STAGE" "$DIST/ryte_${VERSION}_amd64.deb"

step "Portable archive"
rm -rf "$DIST/RYTE-linux-x64"
cp -r "$APP" "$DIST/RYTE-linux-x64"
cp "$ROOT/resources/app/ryte.png" "$DIST/RYTE-linux-x64/"
tar -C "$DIST" -czf "$DIST/RYTE-linux-x64.tar.gz" RYTE-linux-x64
rm -rf "$DIST/RYTE-linux-x64"
echo "Created $DIST/ryte_${VERSION}_amd64.deb and $DIST/RYTE-linux-x64.tar.gz"
