#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds KettlePlayer-<version>-x86_64.AppImage inside an ubuntu:24.04 container
# (CI uses the same script). Bundles Qt and libmpv; Whisper uses the system's
# whisper.cpp + ffmpeg when present. Runs on distros at least as new as the
# build base (glibc 2.39: Ubuntu 24.04, Debian 13, Fedora 40+, Arch…).
#   packaging/appimage/build-appimage.sh <output-dir>
set -euo pipefail
OUT="${1:?output directory}"
mkdir -p "$OUT" && OUT="$(cd "$OUT" && pwd)"   # the script changes directory later
SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends \
    build-essential cmake ninja-build pkg-config file curl ca-certificates \
    qt6-base-dev libqt6opengl6-dev libmpv-dev qt6-wayland qt6-base-dev-tools \
    libxcb-cursor0 xvfb xauth libgl1-mesa-dri weston > /dev/null

VERSION="$(sed -n 's/^ *VERSION \([0-9.]*\)$/\1/p' "$SRC/CMakeLists.txt" | head -1)"
BUILD="$(mktemp -d)"
APPDIR="$BUILD/AppDir"
cmake -S "$SRC" -B "$BUILD/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr -DKP_BUILD_TESTS=OFF -DKP_BUILD_TOOLS=OFF
cmake --build "$BUILD/build"
DESTDIR="$APPDIR" cmake --install "$BUILD/build"

# Pinned packaging tools (checksums verified).
TOOLS="$BUILD/tools"
mkdir -p "$TOOLS"
fetch() {   # url sha256 file
    curl -sL --fail -o "$TOOLS/$3" "$1"
    echo "$2  $TOOLS/$3" | sha256sum -c --quiet
    chmod +x "$TOOLS/$3"
}
fetch https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage \
      c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d linuxdeploy-x86_64.AppImage
fetch https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage \
      15106be885c1c48a021198e7e1e9a48ce9d02a86dd0a1848f00bdbf3c1c92724 linuxdeploy-plugin-qt-x86_64.AppImage

export APPIMAGE_EXTRACT_AND_RUN=1          # no FUSE needed in containers
export QMAKE=/usr/bin/qmake6
export EXTRA_PLATFORM_PLUGINS="libqwayland-egl.so;libqwayland-generic.so;libqoffscreen.so"
export EXTRA_QT_MODULES="waylandclient"
export LDAI_OUTPUT="KettlePlayer-${VERSION}-x86_64.AppImage"
cd "$BUILD"
# Qt's Wayland platform plugin needs its shell, graphics and decoration plugins;
# linuxdeploy-plugin-qt doesn't ship them, so copy them and let linuxdeploy add
# their libraries.
QT_PLUGINS=/usr/lib/x86_64-linux-gnu/qt6/plugins
WAYLAND_PLUGINS="wayland-shell-integration wayland-graphics-integration-client wayland-decoration-client"
DEPS_ONLY=()
for d in $WAYLAND_PLUGINS; do
    mkdir -p "$APPDIR/usr/plugins/$d"
    cp "$QT_PLUGINS/$d"/*.so "$APPDIR/usr/plugins/$d/"
    DEPS_ONLY+=(--deploy-deps-only "$APPDIR/usr/plugins/$d")
done
# The bundled Qt 6.4 shows an invisible window on Wayland with NVIDIA's driver and
# has no fractional scaling there, so prefer XWayland unless the user picked a
# platform. linuxdeploy's AppRun sources every script in apprun-hooks/.
mkdir -p "$APPDIR/apprun-hooks"
cat > "$APPDIR/apprun-hooks/kettleplayer-hook.sh" <<'HOOK'
if [ -z "${QT_QPA_PLATFORM:-}" ] && [ -n "${DISPLAY:-}" ]; then
    export QT_QPA_PLATFORM=xcb
fi
HOOK
# libmpv links the JACK client library, which AppImage tooling never bundles
# (it expects the host to have it); many desktops don't, so ship it.
PATH="$TOOLS:$PATH" linuxdeploy-x86_64.AppImage --appdir "$APPDIR" --plugin qt --output appimage \
    --library /usr/lib/x86_64-linux-gnu/libjack.so.0 "${DEPS_ONLY[@]}" \
    --desktop-file "$APPDIR/usr/share/applications/io.github.NikosTsiligaridis.KettlePlayer.desktop" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/256x256/apps/kettleplayer.png"

mkdir -p "$OUT"
cp "$BUILD/$LDAI_OUTPUT" "$OUT/"
cd "$BUILD"
"$OUT/$LDAI_OUTPUT" --appimage-extract > /dev/null
grep -q kettleplayer-hook.sh squashfs-root/AppRun || { echo "AppRun doesn't run kettleplayer-hook.sh"; exit 1; }
for d in $WAYLAND_PLUGINS; do
    ls squashfs-root/usr/plugins/"$d"/*.so > /dev/null || { echo "missing Qt plugins: $d"; exit 1; }
done

# Starts and keeps running for 8 s (exit 124 = still running when timeout hit).
# /new: a leftover instance from the previous run must not take over the launch.
smoke() {   # name command...
    local name="$1"; shift
    set +e
    LIBGL_ALWAYS_SOFTWARE=1 timeout 8 "$@" > "$BUILD/$name.log" 2>&1
    local code=$?
    set -e
    cat "$BUILD/$name.log"
    if grep -q -E "error while loading shared libraries|could not load the Qt platform plugin|no Qt platform plugin|Failed to load client buffer integration|No shell integration|Loading shell integration failed|Failed to create context" "$BUILD/$name.log" \
       || [ "$code" -ne 124 ]; then
        echo "AppImage failed to start on $name (exit $code)"; exit 1
    fi
}
echo "== smoke test: X11 (virtual display, software OpenGL)"
smoke x11 xvfb-run -a -s "-screen 0 1280x800x24" squashfs-root/AppRun /new
echo "== smoke test: Wayland (headless weston, software OpenGL)"
export XDG_RUNTIME_DIR="$BUILD/xdg"; mkdir -p -m 700 "$XDG_RUNTIME_DIR"
LIBGL_ALWAYS_SOFTWARE=1 weston --backend=headless --renderer=gl --socket=kp-test > "$BUILD/weston.log" 2>&1 &
WESTON=$!
for _ in $(seq 50); do [ -S "$XDG_RUNTIME_DIR/kp-test" ] && break; sleep 0.1; done
WAYLAND_DISPLAY=kp-test QT_QPA_PLATFORM=wayland smoke wayland squashfs-root/AppRun /new
kill "$WESTON"
echo "OK: $OUT/$LDAI_OUTPUT"
