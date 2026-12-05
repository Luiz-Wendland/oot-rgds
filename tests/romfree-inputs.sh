#!/bin/bash
# Cross-link a synthetic reservation from JSON only. No ROM, no QEMU.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
donor=$(cd "${1:?pinned public donor required}" && pwd)
cc="${AARCH64_CC:-aarch64-linux-gnu-gcc}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
python3 "$root/tools/native_romfree_audio.py" --donor "$donor" --out rgds_audio_constants.h --sizes-root .
cat > audio.c <<'EOF'
#include "rgds_audio_constants.h"
#include "assets/audio/sequence_sizes.h"
#include "assets/audio/soundfont_sizes.h"
_Static_assert(NUM_SEQUENCES==109 && NUM_SOUNDFONTS==38, "retail object counts");
_Static_assert(Sequence_0_SIZE==RGDS_AUDIO_SIZE(Sequence_0), "permanent sequence size");
_Static_assert(Soundfont_0_SIZE==RGDS_AUDIO_SIZE(Soundfont_0), "permanent font 0");
_Static_assert(Soundfont_1_SIZE==RGDS_AUDIO_SIZE(Soundfont_1), "permanent font 1");
_Static_assert(RGDS_AUDIO_START(SampleBank_0)==0u, "sample bank start");
_Static_assert(RGDS_AUDIO_SIZE(SampleBank_0)>0u, "sample bank size");
_Static_assert(RGDS_AUDIO_SIZE(Sequence_100)>0u, "sequence size");
_Static_assert(RGDS_AUDIO_SIZE(Soundfont_0)>0u, "soundfont size");
int audio_fixture(void){return RGDS_AUDIO_SIZE(Sequence_100);}
EOF
"$cc" -std=c11 -Werror -c audio.c -o audio.o
cat > payload.s <<'EOF'
.section .rgds_asset_fixture, "aw", %progbits
.balign 64
.global fixture_begin
fixture_begin:
.skip 8
.global fixture_value
.type fixture_value, %object
fixture_value:
.asciz "synthetic reference data must never appear"
.size fixture_value, .-fixture_value
.weak fixture_end
fixture_end:
.section .note.GNU-stack, "", %progbits
EOF
cat > reference.ld <<'EOF'
SECTIONS { .rgds_asset_fixture 0x30000000 : { *(.rgds_asset_fixture) } }
INSERT AFTER .bss;
EOF
cat > runtime.c <<'EOF'
#include <stdint.h>
extern unsigned char fixture_begin[], fixture_value[], fixture_end[];
#ifdef HAS_TABLE
#include "native_external_load.h"
extern const RgdsExternalRange gRgdsExternalRanges[];
extern const size_t gRgdsExternalRangeCount;
#endif
int main(void){
#ifdef HAS_TABLE
    if(gRgdsExternalRangeCount!=1 || gRgdsExternalRanges[0].destination!=fixture_begin ||
       gRgdsExternalRanges[0].size!=(uintptr_t)fixture_end-(uintptr_t)fixture_begin)return 2;
#endif
    return (uintptr_t)fixture_value!=(uintptr_t)fixture_begin+8;
}
EOF
link(){
    script=$1 object=$2 output=$3; shift 3
    "$cc" -fno-pie -no-pie -Wl,-Ttext-segment=0x20000000,-z,max-page-size=65536 \
      -Wl,-T,"$script" -I"$root/port" runtime.c "$object" -o "$output" "$@"
}
link reference.ld payload.s reference.elf
tool="$root/tools/native_external_reserve.py"
python3 "$tool" --private-elf reference.elf --format json > layout.json
for form in asm linker table; do
    python3 "$tool" --private-elf reference.elf --format "$form" > "old.$form"
done
mkdir evidence
mv reference.elf payload.s reference.ld evidence/
# The linker input generator now has only JSON. It cannot consume an ELF.
for form in asm linker table; do
    python3 "$tool" --layout layout.json --format "$form" > "new.$form"
    cmp "old.$form" "new.$form"
done
mv new.asm reserve.s
mv new.table table.c
link new.linker reserve.s runtime.elf -DHAS_TABLE table.c
python3 "$root/tools/native_external_layout.py" --private-elf evidence/reference.elf \
    --runtime-elf runtime.elf --page-size 4096 --require-loader-table
PYTHONPATH="$root/tools" python3 -B - <<'PY'
import copy, json
from pathlib import Path
from native_external_reserve import emit
from native_romfree_audio import public_values
layout=json.loads(Path("layout.json").read_text())
assert b"synthetic reference data must never appear" in Path("evidence/reference.elf").read_bytes()
assert b"synthetic reference data must never appear" not in Path("layout.json").read_bytes()
assert b"synthetic reference data must never appear" not in Path("runtime.elf").read_bytes()
for mutate in (
    lambda x:x.update(payload="raw-data"),
    lambda x:x["sections"][0].update(name=".text"),
    lambda x:x["sections"][0].update(size=-1),
    lambda x:x["sections"][0]["symbols"][0].update(name="x\n.byte 1"),
    lambda x:x["sections"][0]["symbols"][0].update(offset=2**32),
    lambda x:x["sections"].append(copy.deepcopy(x["sections"][0])),
):
    bad=copy.deepcopy(layout);mutate(bad)
    try:emit(bad,"asm")
    except ValueError:pass
    else:raise AssertionError("unsafe metadata accepted")
try:public_values("SampleBank_0_Start = 0x0;\n", "")
except (ValueError,KeyError):pass
else:raise AssertionError("incomplete audio contract accepted")
print("PASS: AArch64 metadata-only reservation link, exact layout and no reference bytes; invalid descriptors rejected")
PY
