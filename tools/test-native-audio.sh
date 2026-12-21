#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
donor="$(cd "$1" && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/include/assets/audio" "$tmp/include/tables"
# Synthetic MIPS ELF, never game data. Offsets belong to distinct VMA-zero
# sections; nonzero offsets and alias indices exercise the actual table macros.
cat >"$tmp/probe.s" <<'EOF'
.section .bank,"a",@progbits
.globl Soundfont_0_Start,Soundfont_0_Size
Soundfont_0_Start:
.space 16
.set Soundfont_0_Size,16
.section .seq,"a",@progbits
.globl Sequence_0_Start,Sequence_0_Size,Sequence_1_Start,Sequence_1_Size
Sequence_0_Start:
.space 16
.set Sequence_0_Size,16
Sequence_1_Start:
.space 32
.set Sequence_1_Size,32
.section .sample,"a",@progbits
.globl SampleBank_0_Start,SampleBank_0_Size,SampleBank_2_Start,SampleBank_2_Size
SampleBank_0_Start:
.globl SampleBank_0_SAMPLE_A_Abs,SampleBank_0_SAMPLE_A_Off
SampleBank_0_SAMPLE_A_Abs:
.set SampleBank_0_SAMPLE_A_Off, . - SampleBank_0_Start
.space 64
.set SampleBank_0_Size,64
SampleBank_2_Start:
.globl SampleBank_2_SAMPLE_B_Abs,SampleBank_2_SAMPLE_B_Off
.space 4
SampleBank_2_SAMPLE_B_Abs:
.set SampleBank_2_SAMPLE_B_Off, . - SampleBank_2_Start
.space 12
.set SampleBank_2_Size,16
EOF
cat >"$tmp/probe.ld" <<'EOF'
SECTIONS {
  ..Audiobank 0 : { *(.bank) }
  ..Audioseq 0 : { *(.seq) }
  ..Audiotable 0 : { *(.sample) }
  /DISCARD/ : { *(*) }
}
EOF
mips-linux-gnu-as -32 -o "$tmp/probe.o" "$tmp/probe.s"
mips-linux-gnu-ld -m elf32btsmip --no-check-sections -T "$tmp/probe.ld" -o "$tmp/ref.elf" "$tmp/probe.o"
cat >"$tmp/retail.ld" <<'EOF'
Soundfont_0_Start = 0x0;
Soundfont_0_Size = 0x10;
Sequence_0_Start = 0x0;
Sequence_0_Size = 0x10;
Sequence_1_Start = 0x10;
Sequence_1_Size = 0x20;
SampleBank_0_Start = 0x0;
SampleBank_0_Size = 0x40;
SampleBank_2_Start = 0x40;
SampleBank_2_Size = 0x10;
EOF
python3 "$repo/tools/native_audio_constants.py" --reference "$tmp/ref.elf" --retail-symbols "$tmp/retail.ld" --out "$tmp/include/rgds_audio_constants.h"
sed 's/0x40/0x41/' "$tmp/retail.ld" >"$tmp/bad.ld"
if python3 "$repo/tools/native_audio_constants.py" --reference "$tmp/ref.elf" --retail-symbols "$tmp/bad.ld" --out "$tmp/invalid.h"; then
    echo 'mismatched retail/reference audio offsets accepted' >&2; exit 1
fi
test ! -e "$tmp/invalid.h"
grep -v '^SampleBank_2_Size' "$tmp/retail.ld" >"$tmp/missing.ld"
if python3 "$repo/tools/native_audio_constants.py" --reference "$tmp/ref.elf" --retail-symbols "$tmp/missing.ld" --out "$tmp/invalid.h"; then
    echo 'missing retail audio symbol accepted' >&2; exit 1
fi
test ! -e "$tmp/invalid.h"
python3 "$repo/tools/native_audio_offsets.py" --reference "$tmp/ref.elf" --retail-symbols "$tmp/retail.ld" --out "$tmp/offsets.ld"
grep -Fx 'SampleBank_0_SAMPLE_A_Off = 0x00000000;' "$tmp/offsets.ld"
grep -Fx 'SampleBank_2_SAMPLE_B_Off = 0x00000004;' "$tmp/offsets.ld"
# Check a genuine AArch64 data relocation resolves to the scalar offset,
# not the linked absolute cartridge position or an allocated host pointer.
cat >"$tmp/sample-offsets.c" <<'EOF'
#include <stdint.h>
extern unsigned char SampleBank_0_SAMPLE_A_Off[], SampleBank_2_SAMPLE_B_Off[];
static void* volatile samples[] = {SampleBank_0_SAMPLE_A_Off, SampleBank_2_SAMPLE_B_Off};
int main(void) { return (uintptr_t)samples[0] != 0 || (uintptr_t)samples[1] != 4; }
EOF
aarch64-linux-gnu-gcc -static -fno-pie -no-pie "$tmp/sample-offsets.c" "$tmp/offsets.ld" -o "$tmp/sample-offsets"
qemu-aarch64 "$tmp/sample-offsets"
# Corrupt a symbol without altering the sample bank layout.
sed 's/\.set SampleBank_2_SAMPLE_B_Off, . - SampleBank_2_Start/.set SampleBank_2_SAMPLE_B_Off, 5/' "$tmp/probe.s" >"$tmp/bad-offset.s"
mips-linux-gnu-as -32 -o "$tmp/bad-offset.o" "$tmp/bad-offset.s"
mips-linux-gnu-ld -m elf32btsmip --no-check-sections -T "$tmp/probe.ld" -o "$tmp/bad-offset.elf" "$tmp/bad-offset.o"
if python3 "$repo/tools/native_audio_offsets.py" --reference "$tmp/bad-offset.elf" --retail-symbols "$tmp/retail.ld" --out "$tmp/bad-offset.ld"; then
    echo 'incorrect sample offset accepted' >&2; exit 1
fi
test ! -e "$tmp/bad-offset.ld"
echo 'PASS: verified absolute MIPS sample offsets resolve real AArch64 data relocations'
cat >"$tmp/include/assets/audio/samplebank_table.h" <<'EOF'
DEFINE_SAMPLE_BANK(SampleBank_0, MEDIUM_CART, CACHE_LOAD_PERMANENT)
DEFINE_SAMPLE_BANK(SampleBank_2, MEDIUM_CART, CACHE_LOAD_TEMPORARY)
DEFINE_SAMPLE_BANK_PTR(1, MEDIUM_CART, CACHE_LOAD_TEMPORARY)
EOF
cat >"$tmp/include/tables/sequence_table.h" <<'EOF'
DEFINE_SEQUENCE(Sequence_0, NA_BGM_GENERAL_SFX, MEDIUM_CART, CACHE_LOAD_PERMANENT, 0)
DEFINE_SEQUENCE(Sequence_1, NA_BGM_NATURE_AMBIENCE, MEDIUM_CART, CACHE_LOAD_TEMPORARY, 0)
DEFINE_SEQUENCE_PTR(NA_BGM_NATURE_AMBIENCE, NA_BGM_FIELD_LOGIC, MEDIUM_CART, CACHE_LOAD_TEMPORARY, 0)
EOF
cat >"$tmp/include/assets/audio/soundfont_table.h" <<'EOF'
DEFINE_SOUNDFONT(Soundfont_0, MEDIUM_CART, CACHE_LOAD_PERMANENT, 1, 2, 3, 4, 5)
EOF
cc=aarch64-linux-gnu-gcc
source "$repo/tools/native-donor-options.sh"
inc="$("$cc" -print-file-name=include)"
flags=(-std=gnu90 -O2 -fno-pie -fno-builtin -funsigned-char -fno-toplevel-reorder
    -nostdinc -isystem "$inc" -include "$repo/port/native_platform_abi.h"
    -I"$repo/port/abi" -I"$repo/port/abi/freestanding" -I"$tmp/include" -I"$donor/port/include" -I"$donor/port/src/gfx"
    -I"$donor/include" -I"$donor/include/libc" -I"$donor/include/audio" -I"$donor/src" -I"$repo/port"
    -DPORT_RGDS_NATIVE -D_LANGUAGE_C -DF3DEX_GBI_2
    -DCOMPILER_GCC -DNON_MATCHING -DAVOID_UB -DPLATFORM_N64=1 -DPLATFORM_GC=0
    -DPLATFORM_IQUE=0 -DOOT_VERSION=NTSC_1_0 -DOOT_REVISION=0 -DOOT_REGION=REGION_US
    -DLIBULTRA_VERSION=LIBULTRA_VERSION_I -DLIBULTRA_PATCH=1 -DDEBUG_FEATURES=0
    -D_MIPS_SZINT=32 -D_MIPS_SZLONG=64 -D_MIPS_SZPTR=64)
for table in samplebank sequence soundfont; do
    "$cc" "${flags[@]}" -c "$repo/port/native_${table}_table.c" -o "$tmp/$table.o"
done
# Inspect actual compiled table objects, not a mock C layout.
PYTHONPATH="$repo/tools" python3 - "$tmp" <<'PY'
import struct, sys
from pathlib import Path
from elfmini import Elf
root=Path(sys.argv[1])
cases=[('samplebank','gSampleBankTable',[(0,64),(64,16),(1,0)]),
       ('sequence','gSequenceTable',[(0,16),(16,32),(1,0)]),
       ('soundfont','gSoundFontTable',[(0,16)])]
for fname,name,entries in cases:
    elf=Elf(root/(fname+'.o'))
    assert elf.bits==64 and elf.data[18:20]==b'\xb7\x00'
    [(n,v,z,k,b,idx)]=[s for s in elf.symbols() if s[0]==name and s[5]!=0]
    assert z==24+16*len(entries), (name,z)
    sec=elf.sections[idx]
    data=elf.section_bytes(sec)[v:v+z]
    assert struct.unpack_from('<h',data)[0]==len(entries)
    assert data[2:24]==bytes(22)
    assert not elf.relocs_for(sec), name
    for i,(start,size) in enumerate(entries):
        assert struct.unpack_from('<II',data,24+16*i)==(start,size)
    if fname=='soundfont':
        assert struct.unpack_from('<HHH',data,24+10)==(0x102,0x304,5)
print('PASS: actual donor ARM64 table symbols, entry stride, offsets, aliases, soundfont metadata')
PY

# The scalar receive bug is independent of ROM extraction. Compile the actual
# patched donor functions and exercise their word decoding under AArch64 QEMU.
if grep -E 'osRecvMesg.*\(OSMesg\*\)&(preloadIndex|sp20)' "$donor/src/audio/internal/load.c"; then
    echo 'unsafe load scalar queue receive remains' >&2; exit 1
fi
donor_options src/audio/internal/thread.c
[[ " ${extra[*]} " == *" -include $repo/port/native_audio_thread.h "* ]] || {
    echo 'missing native audio thread binding' >&2; exit 1;
}
"$cc" "${flags[@]}" -ffunction-sections -fdata-sections \
    -c "$repo/port/native_soundfont.c" -o "$tmp/soundfont.o"
"$cc" "${flags[@]}" -ffunction-sections -fdata-sections \
    -c "$repo/port/native_audio.c" -o "$tmp/native_audio.o"
for src in thread load; do
    donor_options "src/audio/internal/$src.c"
    "$cc" "${flags[@]}" "${extra[@]}" -ffunction-sections -fdata-sections \
        -c "$donor/src/audio/internal/$src.c" -o "$tmp/$src.o"
done
"$cc" "${flags[@]}" -ffunction-sections -fdata-sections \
    -c "$repo/tests/native-audio-queues.c" -o "$tmp/queues.o"
for src in font64 font64_cache; do
    "$cc" -std=c11 -O2 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
        -c "$repo/port/$src.c" -o "$tmp/$src.o"
done
donor_options src/audio/internal/thread.c
"$cc" "${flags[@]}" "${extra[@]}" -c "$repo/tests/native-audio-receive.c" -o "$tmp/receive.o"
"${cc}" -static -no-pie -Wl,--gc-sections "$tmp/receive.o" "$tmp/queues.o" "$tmp/thread.o" "$tmp/load.o" "$tmp/native_audio.o" "$tmp/soundfont.o" "$tmp/font64.o" "$tmp/font64_cache.o" -o "$tmp/queues"
qemu-aarch64 "$tmp/queues"
status=0
qemu-aarch64 "$tmp/queues" missing >"$tmp/frame.log" 2>&1 || status=$?
test "$status" -ge 128
grep -Fq '[native-audio] FRAME vrom=00000000 size=00000002:' "$tmp/frame.log"
echo 'PASS: donor ARM64 scalar and pointer queue messages and missing frame fault'

# Decode synthetic N64 data with the reused bounded decoder, then compile its
# exact native layouts against the pinned donor headers.
for kind in font64 font64-cache; do
    "$cc" -std=c11 -O2 -Wall -Wextra -Werror -static -I"$repo/port" \
        "$repo/tests/$kind.c" "$repo/port/font64.c" "$repo/port/font64_cache.c" \
        -o "$tmp/$kind"
    qemu-aarch64 "$tmp/$kind"
done
"$cc" "${flags[@]}" -I"$repo/port" -c "$repo/tests/native-font64-abi.c" -o "$tmp/font64-abi.o"
echo 'PASS: donor LP64 soundfont graph layout and native envelopes'

# Compile the other actual audio units affected by native graph/cache changes.
for src in heap effects playback seqplayer; do
    donor_options "src/audio/internal/$src.c"
    if [[ "$src" == seqplayer ]]; then extra+=(-DMML_VERSION=MML_VERSION_OOT); fi
    "$cc" "${flags[@]}" "${extra[@]}" -ffunction-sections -fdata-sections \
        -c "$donor/src/audio/internal/$src.c" -o "$tmp/$src.o"
done
aarch64-linux-gnu-nm -u "$tmp/playback.o" | grep -w rgds_audio_envelope
aarch64-linux-gnu-nm -u "$tmp/seqplayer.o" | grep -w rgds_audio_mix_player
"$cc" "${flags[@]}" -c "$repo/tests/native-envelope.c" -o "$tmp/envelope.o"
"$cc" -static -no-pie -Wl,--gc-sections "$tmp/envelope.o" "$tmp/native_audio.o" "$tmp/effects.o" -o "$tmp/envelope"
qemu-aarch64 "$tmp/envelope"
echo 'PASS: aliased sequence ADSR, jump bounds, cycle rejection and native envelope'
"$cc" "${flags[@]}" -c "$repo/port/native_audio_heap.c" -o "$tmp/audio_heap.o"
"$cc" "${flags[@]}" -ffunction-sections -fdata-sections \
    -c "$repo/tests/native-font64-runtime.c" -o "$tmp/font-runtime.o"
"$cc" -static -no-pie -Wl,--gc-sections,-Ttext-segment=0x20000000 \
    "$tmp/font-runtime.o" "$tmp/load.o" "$tmp/native_audio.o" "$tmp/soundfont.o" "$tmp/font64.o" "$tmp/font64_cache.o" -o "$tmp/font-runtime"
qemu-aarch64 "$tmp/font-runtime"
echo 'PASS: actual donor soundfont relocation, native bitfields, preload cancellation and cache reuse'

# The actual donor PI request and sample-cache admission functions, with a
# synthetic synchronous handler. Rejection must be explicit; cache hits
# still work when the per-frame descriptor budget has been exhausted.
ulimit -c 0
"$cc" "${flags[@]}" -ffunction-sections -fdata-sections \
    -c "$repo/tests/native-audio-dma.c" -o "$tmp/dma-test.o"
"$cc" -static -no-pie -Wl,--gc-sections,-Ttext-segment=0x20000000 \
    "$tmp/dma-test.o" "$tmp/load.o" "$tmp/native_audio.o" "$tmp/soundfont.o" "$tmp/font64.o" "$tmp/font64_cache.o" -o "$tmp/dma-test"
qemu-aarch64 "$tmp/dma-test"
for mode in rejected missing full; do
    if qemu-aarch64 "$tmp/dma-test" "$mode" >"$tmp/dma-fault.log" 2>&1; then
        echo "PI fault unexpectedly accepted: $mode" >&2; exit 1
    fi
    grep -F '[native-audio]' "$tmp/dma-fault.log"
done
"$cc" "${flags[@]}" -DPORT_RGDS_REPACKED_ASSETS \
    -I"$repo/port" -c "$repo/port/native_dma.c" -o "$tmp/dma-shim.o"
echo 'PASS: actual donor audio DMA admission, saturation, completion and error propagation'

# Native boot helpers used by banana_main and banana_game_loop are real
# donor definitions, not unresolved 3DS-only declarations.
for src in general session_init session_config; do
    donor_options "src/audio/game/$src.c"
    "$cc" "${flags[@]}" "${extra[@]}" -DMML_VERSION=MML_VERSION_OOT -ffunction-sections -fdata-sections \
        -c "$donor/src/audio/game/$src.c" -o "$tmp/$src.o"
done
aarch64-linux-gnu-nm -g --defined-only "$tmp/general.o" >"$tmp/audio-game-symbols.txt"
for sym in Audio_Init Audio_InitSound Audio_PortEnsureNullChannels Audio_PortInitTables; do
    grep -E " [Tt] $sym$" "$tmp/audio-game-symbols.txt" || {
        echo "Missing native audio boot symbol: $sym" >&2
        exit 1
    }
done
echo 'PASS: actual donor audio boot helpers and session configuration in native build'


# Execute the original audio microcode interpreter on native Acmd packets.
# Low static addresses satisfy the same 32-bit operand contract as the game.
"$cc" "${flags[@]}" -ffunction-sections -fdata-sections \
    -c "$donor/port/src/audio_microcode.c" -o "$tmp/audio-ucode.o"
"$cc" "${flags[@]}" -ffunction-sections -fdata-sections \
    -c "$repo/tests/native-audio-ucode.c" -o "$tmp/audio-ucode-test.o"
"$cc" -static -no-pie -Wl,--gc-sections,-Ttext-segment=0x20000000 \
    "$tmp/audio-ucode-test.o" "$tmp/audio-ucode.o" -o "$tmp/audio-ucode-test"
qemu-aarch64 "$tmp/audio-ucode-test"
echo 'PASS: real AArch64 donor Acmd LOADBUFF/INTERLEAVE/SAVEBUFF PCM, malformed task rejection and invalid sample silence'
