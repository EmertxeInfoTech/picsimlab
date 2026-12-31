#!/bin/bash
# Builds the windowless Windows engine for Jumper.
#   build_headless_w64.sh <output folder> [cache folder]
# Needs the tools in bscripts/jumper/Dockerfile. The cache folder keeps downloads between builds.
set -euo pipefail

SOURCE=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$1" "${2:-$SOURCE/build_headless}"
OUT=$(cd "$1" && pwd)
CACHE=$(cd "${2:-$SOURCE/build_headless}" && pwd)

# The PICSimLab author's Windows development files: libraries, DLLs and the STM32 emulator.
DEV_ZIP=PICSimLab_0.9.3_260920_w64-dev.zip
DEV_URL=https://github.com/lcgamboa/picsimlab/releases/download/v0.9.3/$DEV_ZIP
DEV_SHA256=9a3563ac766fccdfad1b8fc5e8d2d6cf863d6ea091663ac968a0c5311e101a25
NOGUI_URL=https://github.com/lcgamboa/lxrad_nogui
NOGUI_COMMIT=4d4652f
SIMAVR_URL=https://github.com/lcgamboa/simavr
SIMAVR_COMMIT=a85ab767b4340f023819b072830b333d2a91cee7

[ -f "$CACHE/$DEV_ZIP" ] || curl -fsSL -o "$CACHE/$DEV_ZIP" "$DEV_URL"
echo "$DEV_SHA256  $CACHE/$DEV_ZIP" | sha256sum -c -

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
unzip -q "$CACHE/$DEV_ZIP" -d "$WORK/deps"

git clone -q "$NOGUI_URL" "$WORK/nogui"
git -C "$WORK/nogui" checkout -q "$NOGUI_COMMIT"
git -C "$WORK/nogui" apply "$SOURCE/bscripts/jumper/lxrad_nogui-windows.patch"
make -s -C "$WORK/nogui/lib" -j"$(nproc)" liblxrad_NOGUI.a CC=x86_64-w64-mingw32-g++-posix AR=x86_64-w64-mingw32-ar \
    CFLAGS="-O2 -D_LX_NOGUI -D_REENTRANT -D_WIN_ -D_USE_MATH_DEFINES -include ../include/win_compat.h -std=c++17 -I$WORK/deps/dev_w64/include"

# The author's library has simavr without our fixes to its timers and ports. These files go before those in the library, which is
# possible because the fixes don't change the size of anything that the others use.
git clone -q "$SIMAVR_URL" "$WORK/simavr"
git -C "$WORK/simavr" checkout -q "$SIMAVR_COMMIT"
git -C "$WORK/simavr" apply "$SOURCE/bscripts/jumper/simavr.patch"
for file in avr_timer avr_ioport; do
    x86_64-w64-mingw32-gcc-posix -O2 -std=gnu99 -I"$WORK/simavr/simavr/sim" -c "$WORK/simavr/simavr/sim/$file.c" -o "$WORK/$file.o"
done

# Build in a copy, so object files never land in the source tree.
mkdir "$WORK/engine"
cp -r "$SOURCE/src" "$SOURCE/VERSION" "$WORK/engine/"
make -C "$WORK/engine/src" -f Makefile.headless_w64 -j"$(nproc)" PKG=JUMPER DEPS="$WORK/deps" NOGUI="$WORK/nogui" SIMAVR_FIXED="$WORK/avr_timer.o $WORK/avr_ioport.o"

rm -rf "${OUT:?}"/*
cp "$WORK/engine/src/picsimlab_headless.exe" "$OUT/"
cp "$WORK/deps/picsimlab_win64/"*.dll "$OUT/"
rm -f "$OUT"/wx*.dll "$OUT/lxrad.dll"
mkdir -p "$OUT/lib/qemu"
cp "$WORK/deps/picsimlab_win64/lib/qemu/libqemu-stm32.dll" "$OUT/lib/qemu/"
cp -r "$SOURCE/share" "$SOURCE/COPYING" "$OUT/"
file "$OUT/picsimlab_headless.exe"
