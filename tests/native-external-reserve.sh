#!/bin/sh
# AARCH64_CC=... QEMU_AARCH64=... AARCH64_SYSROOT=... sh tests/native-external-reserve.sh
set -eu
: "${AARCH64_CC:?Set the AArch64 Linux GCC path}"
: "${QEMU_AARCH64:?Set QEMU AArch64}"
: "${AARCH64_SYSROOT:?Set the AArch64 sysroot}"
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cd "$tmp"
cat > payload.s <<'EOF'
.section .rgds_asset_fixture, "aw", %progbits
.balign 64
.global fixture_begin
fixture_begin:
.skip 8
.global fixture_value
.type fixture_value, %object
fixture_value:
.asciz "Synthetic private test marker"
.size fixture_value, .-fixture_value
.weak fixture_end
fixture_end:
.section .note.GNU-stack, "", %progbits
EOF
cat > runtime.c <<'EOF'
#include <stdint.h>
#ifdef HAS_TABLE
#include "native_external_load.h"
extern const RgdsExternalRange gRgdsExternalRanges[];
extern const size_t gRgdsExternalRangeCount;
#endif
extern volatile unsigned char fixture_value[];
extern unsigned char fixture_begin[], fixture_end[];
int main(void) {
#ifdef HAS_TABLE
    if (gRgdsExternalRangeCount != 1 ||
        gRgdsExternalRanges[0].destination != fixture_begin ||
        gRgdsExternalRanges[0].size != (uintptr_t)fixture_end - (uintptr_t)fixture_begin ||
        PortRgds_ExternalBytes(gRgdsExternalRanges, gRgdsExternalRangeCount) !=
            96 + gRgdsExternalRanges[0].size) return 2;
#endif
    return (uintptr_t)fixture_value != (uintptr_t)fixture_begin + 8 ||
           (uintptr_t)fixture_end <= (uintptr_t)fixture_value ||
           fixture_value[0] != 0;
}
EOF
cat > reference.ld <<'EOF'
SECTIONS { .rgds_asset_fixture 0x30000000 : { *(.rgds_asset_fixture) } }
INSERT AFTER .bss;
EOF
link() {
  script=$1 object=$2 output=$3
  shift 3
  "$AARCH64_CC" -fno-pie -no-pie -Wl,-Ttext-segment=0x20000000 \
    -Wl,-z,max-page-size=0x10000 -Wl,-T,"$script" -I"$root/port" runtime.c "$object" -o "$output" "$@"
}
link reference.ld payload.s private.elf
for form in asm linker table; do
  python3 "$root/tools/native_external_reserve.py" --private-elf private.elf \
    --format "$form" > "out.$form"
done
mv out.asm reserve.s
mv out.table table.c
link out.linker reserve.s runtime.elf -DHAS_TABLE table.c "$root/port/native_external_load.c"
python3 "$root/tools/native_external_layout.py" --private-elf private.elf \
  --runtime-elf runtime.elf --page-size 65536 --require-loader-table
for f in private runtime; do
  "${AARCH64_CC%gcc}nm" -S "$f.elf" | awk '$NF ~ /^fixture_/' > "$f.symbols"
done
# nm classifies PROGBITS and NOBITS differently; address/size/binding are compared below.
sed -i -e 's/ D / B /' private.symbols
cmp private.symbols runtime.symbols
python3 - <<'PY'
from pathlib import Path
marker = b"Synthetic private test marker"
assert marker in Path("private.elf").read_bytes()
assert marker not in Path("runtime.elf").read_bytes()
PY
"$QEMU_AARCH64" -L "$AARCH64_SYSROOT" ./runtime.elf
if python3 "$root/tools/native_external_reserve.py" --private-elf runtime.elf --format asm > bad.s 2>/dev/null; then
  echo 'NOBITS placeholder accepted as verified reference' >&2
  exit 1
fi
test ! -s bad.s
printf '%s\n' 'Independent ARM64 reservations linked and ran in QEMU'

sed -E 's/(, [0-9]+)u}/, 1u}/' table.c > bad-table.c
link out.linker reserve.s wrong-table.elf -DHAS_TABLE bad-table.c "$root/port/native_external_load.c"
if python3 "$root/tools/native_external_layout.py" --private-elf private.elf \
  --runtime-elf wrong-table.elf --page-size 65536 --require-loader-table > diagnostic 2>&1; then
  echo 'Accepted a table with the wrong compiled extent' >&2
  exit 1
fi
grep -F 'compiled loader table differs from verified ranges' diagnostic
cp reserve.s oversized.s
sed -i '/\.section \.note.GNU-stack/i .skip 8' oversized.s
if link out.linker oversized.s oversized.elf > diagnostic 2>&1; then
  echo 'Link accepted an oversized reservation' >&2
  exit 1
fi
grep -F 'wrong size for .rgds_asset_fixture' diagnostic
