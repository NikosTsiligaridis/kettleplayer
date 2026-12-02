#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds, tests and packages KettlePlayer as a .deb inside an Ubuntu container
# (CI uses the same script). Run as root in a fresh ubuntu:<release> image:
#   packaging/debian/build-deb.sh <distro-tag> <output-dir>     e.g. ubuntu24.04 /out
set -euo pipefail
DISTRO="${1:?distro tag, e.g. ubuntu24.04}"
OUT="${2:?output directory}"
SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends \
    build-essential cmake ninja-build pkg-config file dpkg-dev lintian \
    qt6-base-dev libqt6opengl6-dev libmpv-dev qt6-wayland > /dev/null

BUILD="$(mktemp -d)"
cmake -S "$SRC" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DKP_BUILD_TOOLS=OFF -DKP_PACKAGE_DEB=ON -DKP_DEB_DISTRO="$DISTRO"
cmake --build "$BUILD"
(cd "$BUILD" && QT_QPA_PLATFORM=offscreen ctest --output-on-failure)
(cd "$BUILD" && cpack -G DEB)

mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"   # apt only installs local files given a path with a slash prefix
cp "$BUILD"/kettleplayer_*.deb "$OUT"/
DEB="$(ls "$OUT"/kettleplayer_*_"$DISTRO"_amd64.deb)"
dpkg-deb --info "$DEB" | sed -n '/Package:/,$p'

echo "== lintian"
lintian --fail-on error --suppress-tags no-manual-page,initial-upload-closes-no-bugs "$DEB"

echo "== install / remove test"
apt-get install -y -qq "$DEB" > /dev/null
test -x /usr/bin/kettleplayer
test -f /usr/share/applications/io.github.NikosTsiligaridis.KettlePlayer.desktop
test -f /usr/share/metainfo/io.github.NikosTsiligaridis.KettlePlayer.metainfo.xml
ldd /usr/bin/kettleplayer | grep "not found" && { echo "missing libraries"; exit 1; }
apt-get remove -y -qq kettleplayer > /dev/null
test ! -e /usr/bin/kettleplayer
echo "OK: $DEB"
