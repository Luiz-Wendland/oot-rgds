#!/bin/sh
# AARCH64_CC=... QEMU_AARCH64=... AARCH64_SYSROOT=... sh tests/native-inline-reserve.sh
set -eu
: "${AARCH64_CC:?Set the absolute path to the AArch64 Linux GCC}"
: "${QEMU_AARCH64:?Set QEMU AArch64}"
: "${AARCH64_SYSROOT:?Set the AArch64 sysroot}"
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cd "$tmp"
cat > data.inc.c <<'EOF'
'S', 'y', 'n', 't', 'h', 'e', 't', 'i', 'c', '-', 'D', 'a', 't', 'a', '-', '4', 'b'
EOF
cat > fixture.c <<'EOF'
#define RGDS_ROM_PAYLOAD __attribute__((section(".rgds_payload_inline"), used))
static volatile unsigned char sTexture[] RGDS_ROM_PAYLOAD = {
#include "data.inc.c"
};
static volatile unsigned char* volatile sPointer RGDS_ROM_PAYLOAD = sTexture + 1;
int main(int argc, char** argv) {
    (void)argv;
    if (sizeof(sTexture) != 17) return 2;
    if (argc == 1) return sTexture[0] != 'S' || sPointer != sTexture + 1;
    if (sTexture[0] != 0 || sPointer != 0) return 3;
    sTexture[0] = 'R';
    sPointer = sTexture;
    return *sPointer != 'R';
}
EOF
"$AARCH64_CC" -O2 -g -fno-pie -c fixture.c -o private.o
convert() {
  python3 "$root/tools/native_inline_reserve.py" --objcopy "$1" --input private.o --output "$2"
}
convert "${AARCH64_CC%gcc}objcopy" runtime.o
"${AARCH64_CC%gcc}readelf" -SW runtime.o | grep -E '\.rgds_payload_inline[[:space:]]+NOBITS'
python3 - <<'PY'
from pathlib import Path
marker = b"Synthetic-Data-4b"
assert marker in Path("private.o").read_bytes()
assert marker not in Path("runtime.o").read_bytes()
PY
cat > private.ld <<'EOF'
SECTIONS { .rgds_payload_inline 0x30000000 : { *(.rgds_payload_inline) } }
INSERT AFTER .bss;
EOF
link() {
  "$AARCH64_CC" -no-pie -Wl,-Ttext-segment=0x20000000 \
    -Wl,-z,max-page-size=0x10000 -Wl,-T,"$1" "$2.o" -o "$2.elf"
}
link private.ld private
for form in asm linker; do
  python3 "$root/tools/native_external_reserve.py" --private-elf private.elf \
    --inline-in-code-objects --format "$form" > "runtime.$form"
done
! grep -q '\.section \.rgds_payload_inline' runtime.asm
grep -F '.rgds_payload_inline' runtime.linker
link runtime.linker runtime
python3 "$root/tools/native_external_layout.py" --private-elf private.elf \
  --runtime-elf runtime.elf --page-size 65536
"$QEMU_AARCH64" -L "$AARCH64_SYSROOT" ./private.elf
"$QEMU_AARCH64" -L "$AARCH64_SYSROOT" ./runtime.elf zero
if convert /bin/true fake.o 2>/dev/null; then exit 1; fi
test ! -e fake.o
if convert "${AARCH64_CC%gcc}objcopy" private.o 2>/dev/null; then exit 1; fi
printf '%s\n' 'Inline payload reservation survived independent AArch64 link and QEMU'
