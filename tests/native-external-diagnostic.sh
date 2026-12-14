#!/bin/sh
# AARCH64_CC=... sh tests/native-external-diagnostic.sh
set -eu
: "${AARCH64_CC:?Set the AArch64 Linux GCC path}"
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cd "$tmp"
mkdir -p build/rgds-native plan/generated port \
  src/code src/audio src/overlays src/boot src/libu64 src/libc64 src/buffers
touch port/asset_srcs.mk port/audio_syms_stub.ld port/port_stubs.ld plan/generated/rom_symbols.ld stage-empty.rsp
cat > assets.s <<'EOF'
.section .rgds_asset_fixture,"aw",%progbits
.balign 16
.global __rgds_asset_fixture_start, __rgds_asset_fixture_end
__rgds_asset_fixture_start:
.xword 0
__rgds_asset_fixture_end:
.section .oot_gfx_fixups,"a",%progbits
.balign 8
.xword __rgds_asset_fixture_start + 4, __rgds_asset_fixture_start
.section .note.GNU-stack,"",%progbits
EOF
cat > code.c <<'EOF'
#include <stdint.h>
#include "native_external_load.h"
static uint32_t live[2] __attribute__((used)) = {1, 0};
static uint64_t inline_data __attribute__((used, section(".rgds_payload_inline"))) = 42;
extern char __rgds_asset_fixture_start[];
unsigned gVromMapCount = 1;
const unsigned gRgdsRetiredVromCount = 0;
struct Entry { uintptr_t lo, hi; const void *p; };
struct Range { uintptr_t lo, hi; unsigned changed; };
struct Entry gVromMap[] = {{4096, 4104, __rgds_asset_fixture_start}};
const struct Range gRgdsVromRanges[] = {{4096, 4104, 0}}, gRgdsRetiredVrom[] = {{0,0,0}};
static const struct { uintptr_t site, value; } record __attribute__((used, section(".oot_gfx_fixups"))) = {
    (uintptr_t)&live[1], (uintptr_t)__rgds_asset_fixture_start
};
int main(void) { return !PortRgds_ExternalBoot(); }
EOF
python3 - "$root" <<'PY'
from pathlib import Path
import json, sys
sys.path.insert(0, sys.argv[1] + "/tools")
from native_asset_pack import PIN
span = {"fixture": [4096, 4104]}
Path("plan/plan.json").write_text(json.dumps({
    "donor": PIN, "groups": {"fixture": []}, "other": [],
    "layout": {"fixture": {"bytes": 8, "symbols": {}}},
    "native_vrom": span, "original_vrom": span, "deltas": {"fixture": {"same_layout": True}},
}))
PY
"$AARCH64_CC" -fno-pie -I"$root/port" -c code.c -o code.o
"$AARCH64_CC" -fno-pie -std=gnu11 -c "$root/port/native_external_boot.c" -o boot.o
"$AARCH64_CC" -fno-pie -std=gnu11 -c "$root/port/native_external_load.c" -o load.o
"$AARCH64_CC" -fno-pie -std=gnu11 -c "$root/port/native_external_auth.c" -o auth.o
"$AARCH64_CC" -fno-pie -std=gnu11 -c "$root/port/native_external_file.c" -o file.o
python3 "$root/tools/native_link_layout.py" --plan plan/plan.json --format linker > layout.ld
python3 "$root/tools/native_link_layout.py" --plan plan/plan.json --format table > table.s
"$AARCH64_CC" -c table.s -o table.o
"$AARCH64_CC" -no-pie -Wl,-Ttext-segment=0x20000000 -Wl,-z,max-page-size=0x10000 -Wl,-T,layout.ld \
  code.o boot.o auth.o file.o load.o assets.s table.o -o private.raw
python3 "$root/tools/native_gfx_fixups.py" elf private.raw private.fixed
sha256sum private.raw > raw.sha256
external_make() {
  make -s -o private.fixed -f "$root/Makefile.native" \
    RGDS_ASSET_PLAN=plan CC="$AARCH64_CC" OBJCOPY="${AARCH64_CC%gcc}objcopy" \
    RAW_ELF=private.raw ELF=private.fixed RAW_LINK_EVIDENCE=raw.sha256 \
    AUDIO_SAMPLE_OFFSETS=port/audio_syms_stub.ld GROUP_RSP=stage-empty.rsp \
    CODE_OBJS='code.o boot.o auth.o file.o load.o' LINK_LAYOUT=layout.ld LINK_TABLE=table.o TARGET_PAGE_SIZE=65536 \
    -o layout.ld -o table.o "$1"
}
external_make native-external-diagnostic
set -- build/rgds-native/external-diagnostic.*
test "$#" -eq 1
test -f "$1/private-data.bin"
test "$(stat -c %a "$1/private-data.bin")" = 600
test ! -x "$1/runtime.fixed"
sha256sum -c raw.sha256
external_make native-external-player
set -- build/rgds-native/external-player.*
test "$#" -eq 1
test ! -x "$1/runtime.fixed"
test ! -e "$1/private-data.bin"
symbols=$("${AARCH64_CC%gcc}nm" "$1/runtime.fixed")
marker=$(printf '%s\n' "$symbols" | awk '$3 == "__rgds_external_boot" {print $1}')
trust=$(printf '%s\n' "$symbols" | awk '$3 == "gRgdsExternalBootTrust" {print $1}')
test -n "$marker" && test "$marker" = "$trust"
"${AARCH64_CC%gcc}objcopy" --dump-section .rgds_boot_trust=unsealed-trust "$1/runtime.fixed" copy.elf
dd if=/dev/zero of=zero-trust bs=68 count=1 status=none
cmp unsealed-trust zero-trust
cp private.fixed stale.fixed
python3 - "$root/tools" <<'PYTEST'
from pathlib import Path
import sys
sys.path.insert(0, sys.argv[1])
from native_gfx_fixups import checked_link
_, sites = checked_link(Path("private.raw"))
_, off = min(sites.values(), key=lambda record: record[1])
p = Path("private.fixed")
b = bytearray(p.read_bytes())
b[off] ^= 1
p.write_bytes(b)
PYTEST
# The asset/layout gate alone cannot distinguish this mixed private pair.
python3 "$root/tools/native_link_audit.py" --elf private.fixed --plan plan/plan.json
if external_make native-external-diagnostic > stale.log 2>&1; then
  echo 'Mismatched fixed private ELF accepted' >&2
  exit 1
fi
grep -F 'Fixed private ELF does not match the checked raw link' stale.log
test "$(find build/rgds-native -name private-data.bin | wc -l)" -eq 1
mv stale.fixed private.fixed
printf 'code.o\ncode.o\n' > duplicate.txt
mkdir rejected
if python3 "$root/tools/native_external_objects.py" --manifest duplicate.txt --worktree . \
  --objcopy "${AARCH64_CC%gcc}objcopy" --stage rejected > diagnostic 2>&1; then
  echo 'Duplicate manifest entry accepted' >&2
  exit 1
fi
test ! -e rejected/candidate-objects.rsp
grep -F 'invalid or duplicate code-object path' diagnostic
printf '%s\n' 'Private diagnostic Make target built both checked fixtures without touching the source link'
