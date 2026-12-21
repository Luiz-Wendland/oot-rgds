#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0
repo="$(cd "$(dirname "$0")/.." && pwd)"
donor="$(cd "${1:?patched donor checkout}" && pwd)"
cc="${AARCH64_CC:-aarch64-linux-gnu-gcc}"
qemu="${QEMU_AARCH64:-qemu-aarch64}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
inc="$("$cc" -print-file-name=include)"
flags=(-std=gnu11 -O2 -fno-pie -fno-toplevel-reorder -fno-builtin -funsigned-char
    -nostdinc -isystem "$inc" -include "$repo/port/native_platform_abi.h"
    -I"$repo/port/abi" -I"$repo/port/abi/freestanding" -I"$donor/port/include" -I"$donor/port/src/gfx"
    -I"$donor/include" -I"$donor/include/libc" -I"$donor/include/audio" -I"$donor/src"
    -DPORT_RGDS_NATIVE -DPORT_RGDS_STATIC_FIXUPS -D_LANGUAGE_C -DF3DEX_GBI_2
    -DCOMPILER_GCC -DNON_MATCHING -DAVOID_UB -DPLATFORM_N64=1 -DPLATFORM_GC=0
    -DPLATFORM_IQUE=0 -DOOT_VERSION=NTSC_1_0 -DOOT_REVISION=0 -DOOT_REGION=REGION_US
    -DLIBULTRA_VERSION=LIBULTRA_VERSION_I -DLIBULTRA_PATCH=1 -DDEBUG_FEATURES=0
    -D_MIPS_SZINT=32 -D_MIPS_SZLONG=64 -D_MIPS_SZPTR=64)
for kind in good bad; do
    extra=()
    if [[ "$kind" = bad ]]; then extra=(-DBAD_STATIC); fi
    "$cc" "${flags[@]}" "${extra[@]}" -E -P "$repo/tests/native-abi.c" -o "$tmp/$kind.i"
    python3 "$repo/tools/native_gfx_fixups.py" lower "$tmp/$kind.i" "$tmp/$kind.fixed.i"
    "$cc" -std=gnu11 -O2 -fno-pie -fno-toplevel-reorder -fno-builtin -x cpp-output -c "$tmp/$kind.fixed.i" -o "$tmp/$kind.o"
    "$cc" -static -no-pie -Wl,-Ttext-segment=0x20000000 "$tmp/$kind.o" -o "$tmp/$kind.raw"
    if [[ "$kind" = bad ]]; then
        if python3 "$repo/tools/native_gfx_fixups.py" elf "$tmp/$kind.raw" "$tmp/$kind.elf"; then
            echo 'out-of-range static address unexpectedly accepted' >&2; exit 1
        fi
        test ! -e "$tmp/$kind.elf"
    else
        python3 "$repo/tools/native_gfx_fixups.py" elf "$tmp/$kind.raw" "$tmp/$kind.elf"
        chmod 700 "$tmp/$kind.elf" # fixture only
        "$qemu" "$tmp/$kind.elf"
        if "$qemu" "$tmp/$kind.elf" reject-high-pointer; then
            echo 'out-of-range dynamic address unexpectedly accepted' >&2; exit 1
        fi
        if "$qemu" "$tmp/$kind.elf" audio-high-pointer; then
            echo 'out-of-range audio address unexpectedly accepted' >&2; exit 1
        fi
    fi
done
echo 'PASS: actual donor ARM64 Gfx relocations, SceneCmd overlays, S2DEX, Acmd and native queue ABI'

# Compile the actual freestanding SystemArena and SysCfb shims and link to
# the hosted low-address allocator, not just a stand-alone allocator test.
"$cc" "${flags[@]}" -I"$repo/port" -c "$repo/port/native_system_arena.c" -o "$tmp/arena.o"
"$cc" "${flags[@]}" -I"$repo/port" -c "$repo/port/native_syscfb.c" -o "$tmp/syscfb.o"
"$cc" -std=c11 -Wall -Wextra -Werror -static -O2 -DPORT_RGDS_REPACKED_ASSETS "$repo/tests/native-arena-shims.c" "$repo/port/native_lowmem.c" "$repo/port/native_arena.c" "$tmp/arena.o" "$tmp/syscfb.o" -o "$tmp/shims"
"$qemu" "$tmp/shims"

# Reproduce the second-pass generated segment-header include precedence in
# the real native Main translation unit, without ROM or extracted assets.
source "$repo/tools/native-donor-options.sh"
source "$repo/tools/test-native-dampe.sh"
python3 "$repo/tests/donor_miyoo_fixes_fixture.py" "$donor"
donor_options src/code/main.c
mkdir -p "$tmp/plan/generated"
cp "$donor/port/include/3ds_segment_consts.h" "$tmp/plan/generated/3ds_segment_consts.h"
"$cc" -I"$tmp/plan/generated" "${flags[@]}" "${extra[@]}" -std=gnu90 \
    -DPORT_RGDS_REPACKED_ASSETS -DNDEBUG -DMML_VERSION=MML_VERSION_OOT \
    -Werror=implicit-function-declaration -Wno-multichar \
    -I"$donor/port/src" -I"$donor/port/src/gfx/PR" -I"$repo/port" \
    -E -P "$donor/src/code/main.c" -o "$tmp/main.i"
python3 "$repo/tools/native_gfx_fixups.py" lower "$tmp/main.i" "$tmp/main.fixed.i"
"$cc" -std=gnu90 -O2 -fno-builtin -fno-pie -fno-toplevel-reorder \
    -Werror=implicit-function-declaration -x cpp-output -c "$tmp/main.fixed.i" -o "$tmp/main.o"
echo 'PASS: actual native Main compiles with segment-constant macros'
"$cc" "${flags[@]}" -I"$repo/port" -static -no-pie \
    "$repo/port/native_os.c" "$repo/port/native_panel_state.c" "$repo/tests/native-runtime.c" -o "$tmp/runtime-test"
"$qemu" "$tmp/runtime-test"
for mode in normal autosave; do
    opts=()
    if [[ "$mode" == autosave ]]; then opts=(-DRGDS_PRIVATE_AUTOSAVE); fi
    "$cc" "${flags[@]}" "${opts[@]}" -I"$repo/port" -static -no-pie \
        "$repo/port/native_graph.c" "$repo/tests/native-graph.c" -o "$tmp/graph-$mode"
    "$qemu" "$tmp/graph-$mode"
done
echo 'PASS: cooperative OS, audio acknowledgement, HUD, icon DMA and normal/error state transitions'
python3 "$repo/tools/audit_segment_externs.py" "$donor" --header "$tmp/plan/generated/3ds_segment_consts.h"

# Check native formatting via the actual donor wrappers, not a mock sprintf.
for unit in sprintf aprintf; do
    "$cc" "${flags[@]}" -c "$donor/src/libc64/$unit.c" -o "$tmp/$unit.o"
done
"$cc" "${flags[@]}" -c "$repo/port/native_retail_dd.c" -o "$tmp/retail-dd.o"
"$cc" -std=gnu11 -O2 -fno-builtin -I"$donor/include" -c "$repo/port/native_printf.c" -o "$tmp/native-printf.o"
"$cc" -std=gnu11 -O2 -fno-builtin -static -I"$donor/include" \
    "$repo/tests/native-printf.c" "$tmp/sprintf.o" "$tmp/aprintf.o" \
    "$tmp/retail-dd.o" "$tmp/native-printf.o" -o "$tmp/printf-test"
"$qemu" "$tmp/printf-test"
echo 'PASS: actual donor sprintf/vsprintf/PrintUtils callback formatting on AArch64'

# Exercise indexed provenance with actual production implementation on AArch64.
"$cc" -std=c11 -O2 -Wall -Wextra -Werror -static -I"$repo/port" -I"$donor/port/include" \
    "$repo/tests/native-texture-ranges.c" "$repo/port/native_texture_order.c" -o "$tmp/texture-ranges"
"$qemu" "$tmp/texture-ranges"

# Actual DMA shim plus actual VROM map lookup, using non-game synthetic bytes.
# Raw reads cannot be accidentally redirected to expanded native assets.
python3 - "$tmp/synthetic-cart.bin" <<'PY'
from pathlib import Path
import sys
Path(sys.argv[1]).write_bytes(bytes(range(128)))
PY
"$cc" "${flags[@]}" -DPORT_RGDS_REPACKED_ASSETS -ffunction-sections -fdata-sections \
    -I"$repo/port" -c "$repo/port/native_dma.c" -o "$tmp/native-dma.o"
"$cc" -std=c11 -O2 -Wall -Wextra -Werror -fno-pie -ffunction-sections \
    -c "$repo/port/native_cartridge.c" -o "$tmp/native-cartridge.o"
"$cc" -std=c11 -O2 -Wall -Wextra -Werror -fno-pie -ffunction-sections -fdata-sections \
    -c "$repo/port/native_sram.c" -o "$tmp/native-storage.o"
dma_objects=("$tmp/native-dma.o" "$tmp/native-cartridge.o" "$tmp/native-storage.o")
"$cc" "${flags[@]}" -ffunction-sections -fdata-sections \
    -c "$repo/tests/native-dma.c" -o "$tmp/native-dma-test.o"
"$cc" -std=c11 -O2 -static -no-pie -Wl,--gc-sections \
    "$tmp/native-dma-test.o" "${dma_objects[@]}" "$repo/port/native_vrom.c" "$repo/port/native_vrom_lookup.c" "$repo/port/native_texture_order.c" -I"$donor/port/include" "$donor/port/src_gen/u32_asset_ranges.c" -o "$tmp/native-dma-test"
"$qemu" "$tmp/native-dma-test" "$tmp/synthetic-cart.bin"
: >"$tmp/empty-cart.bin"
truncate -s 268435457 "$tmp/oversized-cart.bin"
for bad in empty-cart.bin oversized-cart.bin nonexistent-cart.bin; do
    if "$qemu" "$tmp/native-dma-test" "$tmp/$bad" >"$tmp/rom-reject.log" 2>&1; then
        echo "invalid native ROM accepted: $bad" >&2; exit 1
    fi
    grep -E '^\[dma\] (invalid native ROM length or seek|cannot open)' "$tmp/rom-reject.log"
done
echo 'PASS: actual native ROM loader rejects empty, oversized and missing files'
echo 'PASS: actual donor raw cartridge vs repacked VROM DMA, LP64 request layout and bounded completion'

# The full z_demo TU requires generated scene headers. Compile its exact
# normalization implementation, under its actual target guard and donor
# headers, and link the actual retail 64DD detection wrapper.
python3 - "$donor/src/code/z_demo.c" "$tmp/normalizer.c" <<'PY'
import sys
from pathlib import Path
lines=Path(sys.argv[1]).read_text().splitlines(keepends=True)
marker='/* --- PORT: cutscene packed-field byte-order normalization'
starts=[i for i,line in enumerate(lines) if line.startswith(marker)]
if len(starts)!=1 or starts[0]==0:
    raise SystemExit('expected one guarded cutscene normalizer')
a=starts[0]-1
if lines[a].strip()!='#if defined(__3DS__) || defined(PORT_RGDS_NATIVE)':
    raise SystemExit('unexpected cutscene normalizer guard')
# End at the normalizer's own closing guard, not at ProcessScript:
# later donor patches insert unrelated gameplay helpers before that function.
ends=[i for i in range(a+2,len(lines)) if lines[i].startswith('/* --- END PORT ')]
if not ends or ends[0]+1>=len(lines) or lines[ends[0]+1].strip()!='#endif':
    raise SystemExit('missing cutscene normalizer closing guard')
b=ends[0]+2
Path(sys.argv[2]).write_text('#include "cutscene.h"\n#include "memory_utils.h"\n'+''.join(lines[a:b]))
PY
"$cc" "${flags[@]}" -Werror=implicit-function-declaration -c "$tmp/normalizer.c" -o "$tmp/normalizer.o"
"$cc" "${flags[@]}" -c "$repo/tests/native-cutscene.c" -o "$tmp/cutscene-test.o"
"$cc" -static -no-pie -Wl,-Ttext-segment=0x20000000 "$tmp/cutscene-test.o" "$tmp/normalizer.o" "$tmp/retail-dd.o" -o "$tmp/cutscene-test"
"$qemu" "$tmp/cutscene-test"
"$cc" "${flags[@]}" -I"$repo/port" -static -no-pie \
    "$repo/port/native_cutscene.c" "$repo/tests/native-skip.c" -o "$tmp/skip-test"
"$qemu" "$tmp/skip-test"
echo 'PASS: START skip guard, ocarina, destination and normal stop'
"$cc" "${flags[@]}" -I"$repo/port" -static -no-pie \
    "$repo/port/native_play_hud.c" "$repo/tests/native-play-hud.c" -o "$tmp/play-hud-test"
"$qemu" "$tmp/play-hud-test"
echo 'PASS: lower panel touch guards, C-button exchange, equipment, target and session state'
echo 'PASS: actual donor cutscene normalization, reload invalidation and retail 64DD hardware state'

"$cc" -std=c11 -Wall -Wextra -Werror -static -I"$repo/port" \
    "$repo/port/native_diag.c" "$repo/tests/native-diag.c" -o "$tmp/native-diag"
status=0
"$qemu" "$tmp/native-diag" >"$tmp/crash.log" 2>&1 || status=$?
test "$status" = 139
grep -E '^\[native-crash\].*pc=0x[0-9a-f]+.*lr=0x[0-9a-f]+.*stage=0x0*6 logic=0x0*e6$' "$tmp/crash.log"
status=0
"$qemu" "$tmp/native-diag" trap >"$tmp/trap.log" 2>&1 || status=$?
test "$status" = 133
grep -E '^\[native-crash\] signal=0x0*5 .*pc=0x[0-9a-f]+.*lr=0x[0-9a-f]+.*stage=0x0*6 logic=0x0*e6$' "$tmp/trap.log"
echo 'PASS: AArch64 crash record and signal exit status including SIGTRAP'

# Reproduce the first logo destructor's SRAM initialization on AArch64.
# Link real z_sram, SsSram, PI dispatch and donor file-backed SRAM.
for src in src/code/z_sram.c src/code/z_ss_sram.c port/src/ultra_shims2.c port/src/ultra_shims3.c; do
    donor_options "$src"
    "$cc" "${flags[@]}" "${extra[@]}" -DPORT_RGDS_REPACKED_ASSETS -DNDEBUG -ffunction-sections -fdata-sections \
        -I"$repo/port" -c "$donor/$src" -o "$tmp/$(basename "$src" .c)-sram.o"
done
"$cc" "${flags[@]}" -I"$repo/port" -ffunction-sections -fdata-sections -c "$repo/port/native_slot_io.c" -o "$tmp/slot-sram.o"
"$cc" "${flags[@]}" -I"$repo/port" -ffunction-sections -fdata-sections -c "$repo/port/native_os.c" -o "$tmp/os-sram.o"
"$cc" "${flags[@]}" -I"$repo/port" -ffunction-sections -fdata-sections -c "$repo/port/native_save_session.c" -o "$tmp/session-sram.o"
"$cc" "${flags[@]}" -I"$repo/port" -static -no-pie "$repo/tests/native-save-session.c" "$tmp/session-sram.o" -o "$tmp/session-test"
"$qemu" "$tmp/session-test"
"$cc" "${flags[@]}" -ffunction-sections -fdata-sections -c "$repo/tests/native-sram.c" -o "$tmp/sram-test.o"
"$cc" -static -no-pie -Wl,--gc-sections "$tmp/sram-test.o" "$tmp/"*-sram.o "${dma_objects[@]}" "$repo/port/rgds_autosave.c" "$repo/port/native_vrom.c" "$repo/port/native_vrom_lookup.c" "$repo/port/native_texture_order.c" -I"$donor/port/include" "$donor/port/src_gen/u32_asset_ranges.c" -o "$tmp/sram-test"
mkdir "$tmp/private-sram"
(cd "$tmp/private-sram"; "$qemu" "$tmp/sram-test" write; test "$(wc -c <oot-native.sram)" = 32768; "$qemu" "$tmp/sram-test" read)
echo 'PASS: actual retail logo SRAM initialization, header/offset DMA and persistence on AArch64'
mkdir "$tmp/private-save-slots"
(cd "$tmp/private-save-slots"; "$qemu" "$tmp/sram-test" create; test "$(wc -c <oot-native.sram)" = 32768; "$qemu" "$tmp/sram-test" verify)
echo 'PASS: real AArch64 save creation, slot padding, copy, backup repair, erase and process restart'

# Real donor libultra math, including the title projection and Epona's
# independent skin matrix packer. GC removes unrelated engine routines.
for src in src/libultra/gu/cosf.c src/libultra/gu/sinf.c src/libultra/gu/perspective.c src/code/z_skin_matrix.c port/src/misc_freestanding.c; do
    donor_options "$src"
    "$cc" "${flags[@]}" "${extra[@]}" -DNDEBUG -fno-strict-aliasing -ffunction-sections -fdata-sections \
        -c "$donor/$src" -o "$tmp/$(basename "$src" .c)-math.o"
done
"$cc" "${flags[@]}" -fno-strict-aliasing -ffunction-sections -fdata-sections \
    -c "$repo/port/native_matrix.c" -o "$tmp/native-matrix-math.o"
"$cc" "${flags[@]}" -fno-strict-aliasing -ffunction-sections -fdata-sections \
    -c "$repo/tests/native-math.c" -o "$tmp/math-test.o"
"$cc" -static -no-pie -Wl,--gc-sections "$tmp/math-test.o" "$tmp/"*-math.o -o "$tmp/math-test"
"$qemu" "$tmp/math-test"
echo 'PASS: native donor libultra trig, perspective and signed skin matrix packing'
"$cc" "${flags[@]}" -static -no-pie "$repo/port/native_scheduler.c" \
    "$repo/tests/native-scheduler.c" -o "$tmp/scheduler-test"
"$qemu" "$tmp/scheduler-test"
echo 'PASS: LP64 graphics/audio task identity, swap flags and FIFO acknowledgements'


# The actual retail Font_LoadOrderedFont path that failed after the logo.
# Synthetic message symbols are separated by padding; the real kanji glyph
# offsets are copied through the actual VROM shim (not a mock DMA).
mkdir -p "$tmp/message-headers/assets/text"
printf '%s\n' 'DEFINE_MESSAGE_FFFC(0xFFFC,0,0,0,0,0,0)' > "$tmp/message-headers/assets/text/message_data.h"
printf '%s\n' 'DEFINE_MESSAGE(0x0500,0,0,0)' > "$tmp/message-headers/assets/text/message_data_staff.h"
"$cc" "${flags[@]}" -I"$repo/port" -I"$tmp/message-headers" -static -no-pie \
    "$repo/port/native_dialogue.c" "$repo/tests/native-dialogue.c" -o "$tmp/dialogue-test"
"$qemu" "$tmp/dialogue-test"
echo 'PASS: NTSC fallback, missing staff message, owl choices and narrow/wide reveal guards'

# Combiner key decoding and usage policy.
"$cc" "${flags[@]}" -I"$repo/port" -static -no-pie \
    "$repo/tests/native-cc-key.c" -o "$tmp/cc-key-test"
"$qemu" "$tmp/cc-key-test"
echo 'PASS: combiner 1/2-cycle mux key, alpha liveness and shader usage'

# Texture cache identity and upload-shape policy.
"$cc" "${flags[@]}" -I"$repo/port" -static -no-pie \
    "$repo/tests/native-texture-key.c" -o "$tmp/texture-key-test"
"$qemu" "$tmp/texture-key-test"
echo 'PASS: texture cache mirror/spans, stride invalidation, palette key and upload compaction'

# Audio loader policy: PI admission, slot reuse, table validation and faults.
# Only link the loader here. The separate audio suite links the envelope
# reader with effects.c and verifies both production call sites.
"$cc" "${flags[@]}" -I"$repo/port" -static -no-pie -ffunction-sections -Wl,--gc-sections \
    "$repo/port/native_audio.c" "$repo/tests/native-audio.c" -o "$tmp/audio-test"
"$qemu" "$tmp/audio-test"
for bad in short-index long-index dma-bad dma-overflow dma-rejected sync-missing \
           async-full table-header table-rebase table-alias table-overflow alloc-zero; do
    status=0
    "$qemu" "$tmp/audio-test" "$bad" || status=$?
    case "$bad" in
        table-*|alloc-zero) expected=8 ;;
        *) expected=9 ;;
    esac
    if [[ $status != "$expected" ]]; then
        echo "audio $bad: expected $expected, got $status" >&2
        exit 1
    fi
done
echo 'PASS: audio PI admission, slot reuse, synchronous DMA faults and table rebase checks'
python3 - "$tmp/messages.json" "$repo" <<'PY'
import json,sys
from pathlib import Path
sys.path.insert(0,str(Path(sys.argv[2])/'tools'))
from native_message_spans import render
plan={'layout':{
 'jpn_message_data_static':{'bytes':32,'symbols':{'_message_0xFFFC_jpn':[8,8],'_message_0x0001_jpn':[24,4]}},
 'nes_message_data_static':{'bytes':32,'symbols':{'_message_0x0001_nes':[4,4]}},
 'staff_message_data_static':{'bytes':32,'symbols':{'_message_0x0500_staff':[12,3]}}}}
for bad in ([31,8],[8,7],[20,8]):
    p=json.loads(json.dumps(plan))
    p['layout']['jpn_message_data_static']['symbols']['_message_0xFFFC_jpn']=bad
    try:render(p)
    except ValueError:continue
    raise AssertionError('invalid span accepted')
Path(sys.argv[1]).write_text(json.dumps(plan))
PY
python3 "$repo/tools/native_message_spans.py" --plan "$tmp/messages.json" --out "$tmp/rgds_message_spans.h"
"$cc" "${flags[@]}" -I"$tmp/message-headers" -I"$repo/port" -ffunction-sections -fdata-sections \
    -c "$repo/port/native_font.c" -o "$tmp/font.o"
"$cc" "${flags[@]}" -ffunction-sections -fdata-sections \
    -c "$donor/port/src/kanread_port.c" -o "$tmp/kanread.o"
"$cc" "${flags[@]}" -I"$repo/port" -ffunction-sections -fdata-sections \
    -c "$repo/tests/native-font.c" -o "$tmp/font-test.o"
"$cc" -std=c11 -Wall -Wextra -Werror -O2 -static -no-pie -Wl,--gc-sections \
    -I"$tmp" -I"$repo/port" -I"$donor/port/include" \
    "$tmp/font-test.o" "$tmp/font.o" "$tmp/kanread.o" "${dma_objects[@]}" \
    "$repo/port/native_messages.c" "$repo/port/native_vrom.c" "$repo/port/native_vrom_lookup.c" "$repo/port/native_texture_order.c" "$donor/port/src_gen/u32_asset_ranges.c" \
    "$repo/tests/native-messages.S" -o "$tmp/font-test"
"$qemu" "$tmp/font-test" "$tmp/synthetic-cart.bin"
echo 'PASS: real NTSC ordered font initialization, actual kanji DMA, bounded JPN/NES/staff messages on AArch64'


# Execute actual native object-list handlers with NDEBUG. No original assets.
"$cc" "${flags[@]}" -DNDEBUG -I"$repo/port" -ffunction-sections -fdata-sections \
    -c "$repo/port/native_scene.c" -o "$tmp/scene-native.o"
donor_options src/code/z_scene.c
"$cc" "${flags[@]}" "${extra[@]}" -DNDEBUG -I"$repo/port" -ffunction-sections -fdata-sections \
    -c "$donor/src/code/z_scene.c" -o "$tmp/scene-object.o"
"$cc" "${flags[@]}" -I"$repo/port" -ffunction-sections -fdata-sections \
    -c "$repo/tests/native-scene-objects.c" -o "$tmp/scene-object-test.o"
"$cc" -static -no-pie -Wl,--gc-sections,-Ttext-segment=0x20000000 \
    "$tmp/scene-object-test.o" "$tmp/scene-object.o" "$tmp/scene-native.o" -o "$tmp/scene-object-test"
"$qemu" "$tmp/scene-object-test"
for bad in capacity invalid span; do
    status=0
    "$qemu" "$tmp/scene-object-test" "$bad" || status=$?
    test "$status" -ge 128
done
echo 'PASS: actual native object list shrink/empty/reuse, aligned slots and NDEBUG bounds rejection'


# Actual first-room reservation, ping-pong requests and queue completion.
"$cc" "${flags[@]}" -ffunction-sections -DNDEBUG -I"$repo/port" -c "$repo/port/native_room.c" -o "$tmp/native-room-request.o"
donor_options "src/code/z_room.c"
"$cc" "${flags[@]}" "${extra[@]}" -DNDEBUG -I"$repo/port" \
    -E -P "$donor/src/code/z_room.c" -o "$tmp/native-room.i"
python3 "$repo/tools/native_gfx_fixups.py" lower "$tmp/native-room.i" "$tmp/native-room.fixed.i"
"$cc" -std=gnu11 -O2 -fno-pie -fno-toplevel-reorder -fno-builtin -ffunction-sections -fdata-sections \
    -x cpp-output -c "$tmp/native-room.fixed.i" -o "$tmp/native-room.o"
"$cc" "${flags[@]}" -I"$repo/port" -ffunction-sections -fdata-sections \
    -c "$repo/tests/native-room-transition.c" -o "$tmp/native-room-test.o"
"$cc" -static -no-pie -Wl,--gc-sections,-Ttext-segment=0x20000000 \
    "$tmp/native-room-test.o" "$tmp/native-room.o" "$tmp/native-room-request.o" -o "$tmp/native-room-test"
"$qemu" "$tmp/native-room-test"
"$qemu" "$tmp/native-room-test" dma-rejected
for bad in index overlap; do
    status=0
    "$qemu" "$tmp/native-room-test" "$bad" || status=$?
    test "$status" -ge 128
done
echo 'PASS: actual native room bank alignment, alternating page DMA and completion, index/overlap rejection'


# Native dispatcher uses real LP64 SceneCmd and the real segment resolver.
"$cc" "${flags[@]}" -DNDEBUG -DPORT_RGDS_REPACKED_ASSETS -I"$repo/port" -static -no-pie -Wl,-Ttext-segment=0x20000000 \
    "$repo/tests/native-scene-commands.c" -o "$tmp/native-scene-commands"
"$qemu" "$tmp/native-scene-commands"
for bad in table cycle layer pointer room negative missing vrom unknown; do
    status=0
    "$qemu" "$tmp/native-scene-commands" "$bad" || status=$?
    if [[ $status != 7 ]]; then
        echo "scene $bad: expected SceneFault (7), got $status" >&2
        exit 1
    fi
done
echo 'PASS: native scene dispatcher, direct/segmented alternates, adult-night fallback, immutable commands and bounds/cycle rejection'


# The physical b133a59 crash was a 0x86-byte stale VROM read during player
# initialization. Execute the original Link-animation task, not a copy stub.
donor_options src/code/z_skelanime.c
"$cc" "${flags[@]}" "${extra[@]}" -DNDEBUG -I"$repo/port" -E -P "$donor/src/code/z_skelanime.c" -o "$tmp/linkanim.i"
python3 "$repo/tools/native_gfx_fixups.py" lower "$tmp/linkanim.i" "$tmp/linkanim.fixed.i"
"$cc" -std=gnu11 -O2 -fno-pie -fno-toplevel-reorder -fno-builtin -ffunction-sections -fdata-sections \
    -x cpp-output -c "$tmp/linkanim.fixed.i" -o "$tmp/linkanim.o"
"$cc" "${flags[@]}" -ffunction-sections -fdata-sections -c "$repo/tests/native-link-animation.c" -o "$tmp/linkanim-test.o"
"$cc" -static -no-pie -Wl,--gc-sections,-Ttext-segment=0x20000000 \
    "$tmp/linkanim-test.o" "$tmp/linkanim.o" -o "$tmp/linkanim-test"
"$qemu" "$tmp/linkanim-test"
for bad in pointer end frame odd limbs; do
    status=0
    "$qemu" "$tmp/linkanim-test" "$bad" || status=$?
    test "$status" -ge 128
done
echo 'PASS: real native Link animation 0x86-byte frames copied from relocated pointers and completion consumed'

# Water spawn binding on AArch64/QEMU: run the full differential, provenance,
# weak/strong ELF binding, and negative-control suite with this toolchain.
AARCH64_CC="$cc" QEMU_AARCH64="$qemu" bash "$repo/tools/test-water-terra.sh" "$donor"
