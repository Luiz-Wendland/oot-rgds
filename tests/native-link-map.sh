#!/bin/sh
# Usage: AARCH64_CC=... QEMU_AARCH64=... AARCH64_SYSROOT=... sh tests/native-link-map.sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${AARCH64_CC:?Set the AArch64 Linux GCC path}"
: "${QEMU_AARCH64:?Set the QEMU AArch64 executable}"
: "${AARCH64_SYSROOT:?Set the GCC sysroot (with its dynamic loader)}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cp "$root/Makefile.native" "$tmp/"
mkdir -p "$tmp/tools" "$tmp/donor"
cp "$root"/tools/native_link_layout.py "$root"/tools/native_asset_pack.py \
   "$root"/tools/elfmini.py "$tmp/tools/"
cd "$tmp/donor"
mkdir -p build/ntsc-1.0 build/rgds-native port plan/generated \
  src/code src/audio src/overlays src/boot src/libu64 src/libc64 src/buffers
touch ../tools/native_audio_offsets.py ../tools/native_audio_constants.py \
   port/asset_srcs.mk port/audio_syms_stub.ld port/port_stubs.ld \
   plan/generated/3ds_segment_consts.h plan/generated/rom_symbols.ld \
   build/ntsc-1.0/oot-ntsc-1.0.elf unused.o
printf '%s\n' '{"donor":"2e5f586466b95fd64eb82914a1fc5e83e3de3f94","groups":{"fixture":[]},"other":[]}' > plan/plan.json
printf '%s\n' 'extern char marker;' 'extern int value(void);' \
  'int main(void) { return (unsigned long)&marker != 0x11 || value() != 7; }' > main.c
printf '%s\n' \
  'static int inline_data __attribute__((used,section(".rgds_payload_inline"))) = 1;' \
  'static int data __attribute__((used,section(".rgds_asset_fixture"))) = 7;' \
  'int value(void) { return data; }' > payload.c
"$AARCH64_CC" -fno-pie -c main.c -o main.o
"$AARCH64_CC" -fno-pie -c payload.c -o payload.o
printf '%s\n' payload.o > fixture.rsp
printf '%s\n' 'marker = 0x11;' > sample.ld
elf=build/rgds-native/oot-rgds-native.unfixed.elf
link() {
  make -s -f ../Makefile.native RGDS_ASSET_PLAN=plan CC="$AARCH64_CC" \
    CODE_OBJS=main.o OBJS=unused.o AUDIO_SAMPLE_OFFSETS=sample.ld \
    ASSET_OBJS= GROUP_RSP=fixture.rsp "$elf"
}
link
sha256sum -c "$elf.link.sha256"
grep -Fx 'LOAD sample.ld' "$elf.map"
grep -Fx 'LOAD payload.o' "$elf.map"
test "$(stat -c %a "$elf.map")" = 600
test "$(stat -c %a "$elf.link.sha256")" = 600
cp "$elf" fixture
chmod 700 fixture
"$QEMU_AARCH64" -L "$AARCH64_SYSROOT" ./fixture
printf '\n# modified\n' >> "$elf.map"
if sha256sum -c "$elf.link.sha256" >/dev/null 2>&1; then
  echo 'Modified map was accepted' >&2
  exit 1
fi
printf '%s\n' 'other = 0x11;' > sample.ld
if link > failed-link.log 2>&1; then
  echo 'Link unexpectedly succeeded without marker' >&2
  exit 1
fi
grep 'undefined reference.*marker' failed-link.log
test ! -e "$elf.link.sha256"
test ! -e "$elf.map.new"
printf '%s\n' 'ROM-free native linker map tests passed'
