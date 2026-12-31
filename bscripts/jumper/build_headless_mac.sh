#!/bin/bash
# Builds the windowless engine and its STM32 and ESP32 emulators for this Mac, for developing Jumper.
#   build_headless_mac.sh <output folder> [cache folder]
# Needs the Xcode command line tools and, from Homebrew: glib pcre2 pkgconf ninja openal-soft libgcrypt pixman gpsim libelf libslirp.
# The result uses Homebrew's libraries, so it runs on the Mac that built it. The cache folder keeps the libraries' builds.
set -euo pipefail

SOURCE=$(cd "$(dirname "$0")/../.." && pwd)
HERE=$SOURCE/bscripts/jumper
mkdir -p "$1" "${2:-$HOME/.cache/jumper-deps}/mac"
OUT=$(cd "$1" && pwd)
CACHE=$(cd "${2:-$HOME/.cache/jumper-deps}/mac" && pwd)
BREW=$(brew --prefix)
JOBS=$(getconf _NPROCESSORS_ONLN)
export CPATH=$BREW/opt/libelf/include:$BREW/opt/libelf/include/libelf LIBRARY_PATH=$BREW/lib

AUTHOR=https://github.com/lcgamboa
NOGUI_COMMIT=4d4652f9
PICSIM_COMMIT=3ee791875e15097a2d219c6afe08a8eadc17b673
SIMAVR_COMMIT=a85ab767b4340f023819b072830b333d2a91cee7
UCSIM_COMMIT=b6e1bf5b5c79301da3b77d236ba6b9071a42ded1
QEMU_COMMIT=8cd69e3b15f92ccfb897639f6fe454ebee61f371
QEMU_ESP32_COMMIT=1d913c12dcc73f03b511d803592183382d818fd9  # of the branch picsimlab-esp32, 10 December 2026

# fetch <name> <commit> [repository]: the source at that commit, in $CACHE/<name>
fetch() {
    [ -d "$CACHE/$1" ] || git clone -q "$AUTHOR/${3:-$1}" "$CACHE/$1"
    git -C "$CACHE/$1" checkout -q -f "$2"
}

# once <name> <what it depends on> <command...>: runs the command unless it has succeeded with the same inputs
once() {
    local name=$1 stamp=$2
    shift 2
    [ "$(cat "$CACHE/$name.built" 2>/dev/null)" = "$stamp" ] && return
    echo "Building $name"
    # Not "|| {...}", which would let the command carry on after a failed step.
    set +e
    (set -e; "$@") > "$CACHE/$name.log" 2>&1
    local code=$?
    set -e
    [ $code = 0 ] || { tail -20 "$CACHE/$name.log"; exit 1; }
    echo "$stamp" > "$CACHE/$name.built"
}

build_picsim() { fetch picsim $PICSIM_COMMIT && make -C "$CACHE/picsim/src" -j"$JOBS"; }
build_simavr() {
    fetch simavr $SIMAVR_COMMIT
    git -C "$CACHE/simavr" apply "$HERE/simavr.patch"
    make -C "$CACHE/simavr" -j"$JOBS" build-simavr RELEASE=1
}
build_ucsim() {
    fetch uCsim_picsimlab $UCSIM_COMMIT
    cd "$CACHE/uCsim_picsimlab"
    ./config_linux.sh && make -j"$JOBS" && make -C picsimlab -j"$JOBS"
}

build_nogui() {
    fetch lxrad_nogui $NOGUI_COMMIT
    git -C "$CACHE/lxrad_nogui" clean -ffdxq
    git -C "$CACHE/lxrad_nogui" apply "$HERE/lxrad_nogui-windows.patch"
    # Only PICSimLab's own workspace files are zips, and Jumper never opens one.
    mkdir -p "$CACHE/lxrad_nogui/include/minizip"
    cat > "$CACHE/lxrad_nogui/include/minizip/zip.h" <<'H'
#pragma once
typedef void* zipFile;
struct zip_fileinfo { unsigned external_fa; };
enum { APPEND_STATUS_CREATE = 0, Z_DEFLATED = 8, Z_DEFAULT_COMPRESSION = -1 };
template <typename... T> zipFile zipOpen(T...) { return 0; }
template <typename... T> int zipOpenNewFileInZip(T...) { return -1; }
template <typename... T> int zipWriteInFileInZip(T...) { return -1; }
template <typename... T> int zipCloseFileInZip(T...) { return -1; }
template <typename... T> int zipClose(T...) { return -1; }
H
    cat > "$CACHE/lxrad_nogui/include/minizip/unzip.h" <<'H'
#pragma once
typedef void* unzFile;
struct unz_file_info { unsigned external_fa; };
enum { UNZ_OK = 0 };
template <typename... T> unzFile unzOpen(T...) { return 0; }
template <typename... T> int unzGoToFirstFile(T...) { return -1; }
template <typename... T> int unzGoToNextFile(T...) { return -1; }
template <typename... T> int unzGetCurrentFileInfo(T...) { return -1; }
template <typename... T> int unzOpenCurrentFile(T...) { return -1; }
template <typename... T> int unzReadCurrentFile(T...) { return -1; }
template <typename... T> int unzCloseCurrentFile(T...) { return -1; }
template <typename... T> int unzClose(T...) { return -1; }
H
    # Linux calls that the Mac doesn't have.
    cat > "$CACHE/lxrad_nogui/include/mac_compat.h" <<'H'
#pragma once
#include <copyfile.h>
#include <mach-o/dyld.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>
static inline ssize_t copy_file_range(int from, void*, int to, void*, size_t size, unsigned) {
    return fcopyfile(from, to, 0, COPYFILE_DATA) ? -1 : (ssize_t)size;
}
static inline ssize_t jumper_readlink(const char* path, char* target, size_t size) {
    if (strcmp(path, "/proc/self/exe")) return readlink(path, target, size);
    uint32_t length = size;
    return _NSGetExecutablePath(target, &length) ? -1 : (ssize_t)strlen(target);
}
#define readlink jumper_readlink
H
    make -C "$CACHE/lxrad_nogui/lib" -j"$JOBS" liblxrad_NOGUI.a CC=clang++ AR=ar \
        CFLAGS="-O2 -w -D_LX_NOGUI -D_REENTRANT -D_USE_MATH_DEFINES -std=c++17 -include ../include/mac_compat.h -I../include -I$BREW/opt/openal-soft/include -I$BREW/include"
}

# build_emulator <folder> <commit> <patch> <arm|xtensa> <library> [more settings]
build_emulator() {
    local name=$1 commit=$2 changes=$3 chip=$4 result=$5
    shift 5
    fetch "$name" "$commit" qemu
    git -C "$CACHE/$name" clean -ffdxq
    patch -s -p1 -d "$CACHE/$name" < "$HERE/$changes"
    # Libraries that QEMU's build would otherwise fetch, if the Windows build has kept them.
    for library in "$CACHE"/../subprojects/*/; do
        [ -d "$library" ] && cp -r "${library%/}" "$CACHE/$name/subprojects/"
    done
    mkdir "$CACHE/$name/build"
    cd "$CACHE/$name/build"
    # Everything off except what the emulated chip needs.
    local disable
    disable=$(../configure --help | sed -nE 's/^  ([a-z][a-z0-9_-]*) .*/--disable-\1/p' | tail -n +2)
    # shellcheck disable=SC2086
    ../configure --target-list="$chip-softmmu" $disable \
        --enable-download --enable-fdt=internal --enable-tcg --enable-system --disable-werror --disable-docs "$@"
    ninja "qemu-system-$chip"
    # Link the same objects again as a library, without the program's own main().
    rm -f "qemu-system-$chip" "qemu-system-$chip-unsigned"
    ninja -v "qemu-system-$chip" > link.log
    local link
    link=$(grep -E '(system|softmmu)_main' link.log | grep -v ' -c ' | tail -1 | sed -E 's/^\[[0-9\/]+\] //; s/ && .*//
        s/qemu-system-'"$chip"'(-unsigned)?\.p\/(system|softmmu)_main\.c\.o//
        s/-o qemu-system-'"$chip"'(-unsigned)?/-dynamiclib -o '"$result"'/')
    eval "$link"
    ls -l "$result"
}

once picsim "$PICSIM_COMMIT" build_picsim
once simavr "$SIMAVR_COMMIT $(shasum "$HERE/simavr.patch" | cut -c1-40)" build_simavr
once uCsim "$UCSIM_COMMIT" build_ucsim
once lxrad_nogui "$NOGUI_COMMIT $(shasum "$HERE/lxrad_nogui-windows.patch" "$HERE/build_headless_mac.sh" | cut -c1-40 | tr '\n' ' ')" build_nogui
once emulator "$QEMU_COMMIT $(shasum "$HERE/emulator.patch" | cut -c1-40)" build_emulator qemu $QEMU_COMMIT emulator.patch arm libqemu-stm32.dylib
once emulator-esp32 "$QEMU_ESP32_COMMIT $(shasum "$HERE/emulator-esp32.patch" | cut -c1-40) slirp" \
    build_emulator qemu-esp32 $QEMU_ESP32_COMMIT emulator-esp32.patch xtensa libqemu-xtensa.dylib --enable-gcrypt --enable-slirp

# The names the engine's sources know the libraries by.
mkdir -p "$CACHE/include"
ln -sfn "$CACHE/picsim/include" "$CACHE/include/picsim"
ln -sfn "$CACHE/simavr/simavr/sim" "$CACHE/include/simavr"
ln -sfn "$CACHE/uCsim_picsimlab/picsimlab" "$CACHE/include/ucsim"

# Build in a copy that is kept, so object files never land in the source tree and the next build is quick.
rsync -a --delete --exclude '*.o' "$SOURCE/src" "$SOURCE/VERSION" "$CACHE/engine/"
make -s -C "$CACHE/engine/src" -f Makefile.headless_mac -j"$JOBS" PKG=JUMPER DEPS="$CACHE" NOGUI="$CACHE/lxrad_nogui" BREW="$BREW"

rm -rf "${OUT:?}"/*
mkdir -p "$OUT/lib/qemu/fw"
cp "$CACHE/engine/src/picsimlab_headless" "$OUT/"
cp "$CACHE/qemu/build/libqemu-stm32.dylib" "$OUT/lib/qemu/"
cp "$CACHE/qemu-esp32/build/libqemu-xtensa.dylib" "$OUT/lib/qemu/"
cp "$CACHE"/qemu-esp32/pc-bios/esp32-v3-rom*.bin "$OUT/lib/qemu/fw/"
cp -r "$SOURCE/share" "$SOURCE/COPYING" "$OUT/"
file "$OUT/picsimlab_headless"
