#!/bin/sh
# AARCH64_CC=... QEMU_AARCH64=... AARCH64_SYSROOT=... sh tests/native-external-gfx.sh
set -eu
: "${AARCH64_CC:?Set the AArch64 Linux GCC path}"
: "${QEMU_AARCH64:?Set QEMU AArch64}"
: "${AARCH64_SYSROOT:?Set the AArch64 sysroot}"
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
tool="$root/tools/native_gfx_fixups.py"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cd "$tmp"
cat > main.c <<'EOF'
#include <stdint.h>
#include <stdio.h>
#define PLACE(s) __attribute__((used, aligned(8), section(s)))
static volatile uint32_t live[2] PLACE(".fixture_live");
static volatile uint32_t reserved[2] PLACE(".rgds_asset_fixture");
struct Fix { uintptr_t site, value; };
#ifndef SKIP_LIVE
static const struct Fix live_record PLACE(".oot_gfx_fixups") = {
    (uintptr_t)&live[1], (uintptr_t)&reserved[DELTA]
};
#endif
#ifdef FULL
static const struct Fix data_record PLACE(".oot_gfx_fixups") = {
    (uintptr_t)&reserved[1], (uintptr_t)&live[0]
};
#endif
int main(int argc, char** argv) {
    if (live[1] != (uintptr_t)&reserved[0]) return 2;
    if (argc == 3) {
        /* Test-only reader: one already-verified record, fixed local destination. */
        FILE* f = fopen(argv[2], "rb");
        uint32_t words[2];
        if (!f || fseek(f, 96, SEEK_SET)) return 3;
        size_t n = fread(words, 1, sizeof(words), f);
        int end = fgetc(f);
        int ok = !ferror(f);
        if (fclose(f) || !ok || n != sizeof(words) || end != EOF) return 3;
        reserved[0] = words[0];
        reserved[1] = words[1];
    }
    return reserved[1] != (argc != 2 ? (uintptr_t)&live[0] : 0);
}
EOF
link() {
    dst=$1 layout=$2
    shift 2
    cat > plan.ld <<EOF
SECTIONS {
    .fixture_live 0x28000000 : { *(.fixture_live) }
    .rgds_asset_fixture 0x30000000 $layout : { *(.rgds_asset_fixture) }
}
INSERT AFTER .bss;
EOF
    "$AARCH64_CC" -O2 -fno-pie -no-pie -Wl,-Ttext-segment=0x20000000 \
      -Wl,-z,max-page-size=0x10000 -Wl,-T,plan.ld "$@" main.c -o "$dst"
}
link private.raw '' -DFULL -DDELTA=0
link runtime.raw '(NOLOAD)' -DDELTA=0
link retained.raw '(NOLOAD)' -DFULL -DDELTA=0
link moved.raw '(NOLOAD)' -DDELTA=1
link missing.raw '(NOLOAD)' -DSKIP_LIVE -DDELTA=0
python3 "$tool" elf private.raw private.fixed
python3 "$tool" external-elf private.raw runtime.raw runtime.fixed --page-size 65536
python3 "$tool" external-elf private.raw retained.raw retained.fixed --page-size 65536
chmod 700 private.fixed runtime.fixed retained.fixed
"$QEMU_AARCH64" -L "$AARCH64_SYSROOT" ./private.fixed
"$QEMU_AARCH64" -L "$AARCH64_SYSROOT" ./runtime.fixed reserved
"$QEMU_AARCH64" -L "$AARCH64_SYSROOT" ./retained.fixed reserved
if python3 "$tool" elf retained.raw wrong-mode.fixed >/dev/null 2>&1; then exit 1; fi
test ! -e wrong-mode.fixed
reject() {
    if python3 "$tool" external-elf private.raw "$1.raw" "$1.fixed" --page-size 65536 > rejection.log 2>&1; then
        echo "Invalid Gfx inventory accepted: $1" >&2
        exit 1
    fi
    test ! -e "$1.fixed"
    grep -F "$2" rejection.log
}
reject moved 'new or moved Gfx site/value'
reject missing 'missing a runtime Gfx record'
printf '%s\n' 'External and private Gfx links passed their AArch64 QEMU fixtures'

bundle="$root/tools/native_external_bundle.py"
python3 "$bundle" prepare-private --private-raw private.raw --runtime-raw runtime.raw \
  --runtime-fixed runtime.fixed --private-output developer-data.bin --page-size 65536
test "$(stat -c %a developer-data.bin)" = 600
check_data() {
  python3 "$bundle" verify-private --runtime-fixed "$1" --data "$2" --page-size 65536
}
check_data runtime.fixed developer-data.bin
mkdir install
cp runtime.fixed developer-data.bin install/
(cd install && "$QEMU_AARCH64" -L "$AARCH64_SYSROOT" ./runtime.fixed load developer-data.bin)
reject_data() {
  if check_data "$1" "$2" > check.log 2>&1; then exit 1; fi
  grep -F "$3" check.log
}
reject_data retained.fixed developer-data.bin 'runtime identity'
cp developer-data.bin damaged.bin
printf '\001' | dd of=damaged.bin bs=1 seek=96 conv=notrunc 2>/dev/null
reject_data runtime.fixed damaged.bin 'checksum mismatch'
head -c 100 developer-data.bin > truncated.bin
reject_data runtime.fixed truncated.bin 'length or checksum mismatch'
cp developer-data.bin wrong-range.bin
printf '\001' | dd of=wrong-range.bin bs=1 seek=48 conv=notrunc 2>/dev/null
reject_data runtime.fixed wrong-range.bin 'does not match a unique runtime reservation'
cp developer-data.bin extra.bin
printf 'x' >> extra.bin
reject_data runtime.fixed extra.bin 'extra bytes'
if python3 "$bundle" prepare-private --private-raw private.raw --runtime-raw runtime.raw \
   --runtime-fixed retained.fixed --private-output wrong-fixed.bin --page-size 65536 > check.log 2>&1; then exit 1; fi
grep -F 'differs from the verified fixed link' check.log
test ! -e wrong-fixed.bin
printf '%s\n' 'External Gfx payload restored from a separate data file under QEMU'
