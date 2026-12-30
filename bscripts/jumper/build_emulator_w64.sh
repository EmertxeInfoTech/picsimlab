#!/bin/bash
# Builds libqemu-stm32.dll, the STM32 emulator, for Windows with full optimisation.
#   build_emulator_w64.sh <output folder> [cache folder]
# Needs the tools in bscripts/jumper/Dockerfile.emulator. The cache folder keeps downloads between builds.
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1" "${2:-/tmp/emulator-cache}"
OUT=$(cd "$1" && pwd)
CACHE=$(cd "${2:-/tmp/emulator-cache}" && pwd)

QEMU_URL=https://github.com/lcgamboa/qemu
QEMU_COMMIT=8cd69e3b15f92ccfb897639f6fe454ebee61f371
CROSS=x86_64-w64-mingw32-

if [ ! -d "$CACHE/emulator.git" ]; then
    git init -q --bare "$CACHE/emulator.git"
fi
git config --global --add safe.directory '*'
git -C "$CACHE/emulator.git" cat-file -e "$QEMU_COMMIT^{commit}" 2>/dev/null ||
    git -C "$CACHE/emulator.git" fetch -q --depth 1 "$QEMU_URL" "$QEMU_COMMIT"

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
mkdir "$WORK/qemu" "$WORK/build"
git -C "$CACHE/emulator.git" archive "$QEMU_COMMIT" | tar -x -C "$WORK/qemu"
if [ -s "$HERE/emulator.patch" ]; then
    patch -s -p1 -d "$WORK/qemu" < "$HERE/emulator.patch"
fi

# Libraries that QEMU's build would otherwise fetch each time.
LIBRARIES="dtc keycodemapdb berkeley-softfloat-3 berkeley-testfloat-3"
for library in $LIBRARIES; do
    if [ -d "$CACHE/subprojects/$library" ]; then
        cp -r "$CACHE/subprojects/$library" "$WORK/qemu/subprojects/"
    fi
done

cd "$WORK/build"
# Everything off except what the emulated chip needs.
DISABLE=$("$WORK/qemu/configure" --help | sed -nE 's/^  ([a-z][a-z0-9_-]*) .*/--disable-\1/p' | tail -n +2)
# shellcheck disable=SC2086
"$WORK/qemu/configure" --cross-prefix="$CROSS" --target-list=arm-softmmu $DISABLE \
    --enable-download --enable-fdt=internal --enable-tcg --enable-system --disable-werror --disable-docs
mkdir -p "$CACHE/subprojects"
for library in $LIBRARIES; do
    if [ -d "$WORK/qemu/subprojects/$library" ] && [ ! -d "$CACHE/subprojects/$library" ]; then
        cp -r "$WORK/qemu/subprojects/$library" "$CACHE/subprojects/"
    fi
done
ninja -j"$(nproc)" qemu-system-arm.exe

# Link the same objects again as a library, without the program's own main().
cat > emulator.def <<'DEF'
EXPORTS
    qemu_init
    qemu_main_loop
    qemu_cleanup
    qmp_quit
    qmp_stop
    qmp_system_reset
    qmp_pmemsave
    qmp_memsave
    qmp_cont
    bql_lock_impl
    bql_unlock
    qemu_picsimlab_register_callbacks
    qemu_picsimlab_set_pin
    qemu_picsimlab_set_apin
    qemu_picsimlab_flash_dump
    qemu_clock_get_ns
    timer_init_full
    timer_mod_ns
    qemu_picsimlab_get_internals
    qemu_picsimlab_get_TIOCM
    qemu_picsimlab_uart_receive
DEF
rm qemu-system-arm.exe
ninja -v -d keeprsp qemu-system-arm.exe > link.log
[ -f qemu-system-arm.exe.rsp ] || tail -1 link.log | sed -E 's/^\[[0-9/]+\] [^ ]+ //' > qemu-system-arm.exe.rsp
sed -E 's/qemu-system-arm\.exe\.p\/system_main\.c\.obj//; s/-o qemu-system-arm\.exe/-shared -o libqemu-stm32.dll emulator.def/' \
    qemu-system-arm.exe.rsp > emulator.rsp
grep -q 'emulator.def' emulator.rsp || sed -i '1s/^/-shared -o libqemu-stm32.dll emulator.def /' emulator.rsp
"${CROSS}g++" @emulator.rsp -static-libgcc -static-libstdc++
"${CROSS}strip" -g libqemu-stm32.dll
cp libqemu-stm32.dll "$OUT/"
"${CROSS}objdump" -p "$OUT/libqemu-stm32.dll" | grep 'DLL Name'
ls -l "$OUT/libqemu-stm32.dll"
