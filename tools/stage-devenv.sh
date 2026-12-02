#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Stage Qt6 + libmpv *development* files into ./.devenv WITHOUT root, building
# against the runtime libraries already installed on the system.
#
# Only needed when you can't run:
#   sudo apt-get install qt6-base-dev libmpv-dev
# (that is the clean, permanent alternative — prefer it when possible).
#
# Usage:  tools/stage-devenv.sh        then:  source .devenv/env.sh
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEV="${ROOT:?}/.devenv"
PFX="$DEV/pfx"
LIB="$PFX/usr/lib/x86_64-linux-gnu"
SYS=/usr/lib/x86_64-linux-gnu

mkdir -p "$DEV/debs"
cd "$DEV/debs"
for p in libmpv-dev qt6-base-dev qt6-base-dev-tools libgl-dev libglx-dev \
         mesa-common-dev libegl-dev libglvnd-dev libglib2.0-dev; do
    ls "${p}"_*.deb >/dev/null 2>&1 || apt-get download "$p" >/dev/null
done

rm -rf "${PFX:?}"
mkdir -p "$PFX"
for d in *.deb; do dpkg-deb -x "$d" "$PFX"; done

# Point the dev .so links at the real runtime libraries.
find "$SYS" -maxdepth 1 \( -name 'libQt6*' -o -name 'libmpv*' -o -name 'libGL*' \
     -o -name 'libEGL*' -o -name 'libOpenGL*' \) -exec ln -sf {} "$LIB/" \;

# mpv.pc lists static-only deps whose .pc files aren't installed.
sed -i '/^Requires\.private:/d; /^Libs\.private:/d' "$LIB/pkgconfig/mpv.pc"

# Qt *Tools targets reference binaries that must exist on disk.
grep -rhoE 'IMPORTED_LOCATION_NONE "\$\{_IMPORT_PREFIX\}[^"]+"' "$LIB"/cmake/Qt6*Tools/*.cmake \
  | sed -E 's/.*_IMPORT_PREFIX\}//; s/"$//' | sort -u | while read -r rel; do
    f="$PFX/usr$rel"
    [ -e "$f" ] && continue
    mkdir -p "$(dirname "$f")"
    base="$(basename "$f")"
    src=""
    for c in "/usr$rel" "/usr/bin/$base" "/usr/lib/qt6/libexec/$base" "/usr/lib/qt6/bin/$base"; do
        [ -e "$c" ] && { src="$c"; break; }
    done
    ln -sf "${src:-/bin/true}" "$f"
done

# Debian's dfsg mkspecs omit linux-g++; Qt's CMake config needs the dir.
MK="$LIB/qt6/mkspecs/linux-g++"
mkdir -p "$MK"
cat > "$MK/qplatformdefs.h" <<'EOF'
#ifndef QPLATFORMDEFS_H
#define QPLATFORMDEFS_H
#include <unistd.h>
#include <signal.h>
#include <dlfcn.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <fcntl.h>
#include <errno.h>
#endif
EOF
printf 'MAKEFILE_GENERATOR = UNIX\nQMAKE_PLATFORM = linux\n' > "$MK/qmake.conf"

cat > "$DEV/env.sh" <<EOF
# Source me before configuring:  source .devenv/env.sh
export DST="$LIB"
export PKG_CONFIG_PATH="$LIB/pkgconfig"
export CMAKE_PREFIX_PATH="$PFX/usr"
export KP_LINK_FLAGS="-L$LIB -Wl,-rpath-link,$LIB"
EOF
echo "staged into $DEV — now: source .devenv/env.sh"
echo "configure: cmake -S . -B build -G Ninja -DCMAKE_EXE_LINKER_FLAGS=\"\$KP_LINK_FLAGS\""
