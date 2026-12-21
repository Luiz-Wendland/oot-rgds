#!/usr/bin/env bash
# Synthetic inputs only. Run after the pinned donor patch stack is applied.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
donor="$(realpath "${1:?pass the patched donor directory}")"
cd "$root"
export AARCH64_CC="${AARCH64_CC:-$(command -v aarch64-linux-gnu-gcc)}"
export QEMU_AARCH64="${QEMU_AARCH64:-$(command -v qemu-aarch64)}"
export AARCH64_SYSROOT="${AARCH64_SYSROOT:-/usr/aarch64-linux-gnu}"
test -x "$AARCH64_CC"
test -x "$QEMU_AARCH64"
test -f "$AARCH64_SYSROOT/lib/ld-linux-aarch64.so.1"
test "$(git -C "$donor" rev-parse HEAD)" = 2e5f586466b95fd64eb82914a1fc5e83e3de3f94
mkdir -p build

# Preserve the original P0 gates. Do not require a retail ROM,
# extracted assets, the developer's VROM plan or a full private ELF.
"$AARCH64_CC" -std=c11 -Wall -Wextra -Werror -static -O2 \
    tests/native-vrom.c port/native_vrom.c port/native_vrom_lookup.c port/native_texture_order.c -I"$donor/port/include" \
    "$donor/port/src_gen/u32_asset_ranges.c" -o build/native-vrom-test
"$QEMU_AARCH64" build/native-vrom-test
"$AARCH64_CC" -std=c11 -Wall -Wextra -Werror -static -O2 \
    tests/native-lowmem.c port/native_lowmem.c port/native_arena.c -o build/native-lowmem-test
"$QEMU_AARCH64" build/native-lowmem-test
make -s -C "$donor" -f "$root/Makefile.native" ARCH= native-manifest > build/native-manifest.txt
for required in native/native_slot_io.c native/native_os.c native/native_panel_state.c native/native_graph.c native/native_font.c native/native_gameplay.c native/native_matrix.c native/native_retail_dd.c native/native_audio_heap.c native/native_scheduler.c native/native_room_jpeg.c native/native_depth.c native/native_system_arena.c native/native_syscfb.c native/native_samplebank_table.c native/native_sequence_table.c native/native_soundfont_table.c native/native_audio.c native/native_room.c native/native_scene.c native/native_camera.c native/native_save_session.c native/native_dialogue.c native/native_play_hud.c native/native_soundfont.c native/native_cutscene.c native/native_dma.c src/code/graph.c src/code/main.c port/src/gfx/gfx_pc.c port/src/audio_microcode.c native/banana_main.c native/banana_game_loop.c; do
    grep -Fx "$required" build/native-manifest.txt
done
if grep -E '^(port/src/(3ds_main|audio_3ds|3ds_compat|rdram_shim)\.c|port/src/gfx3ds/)' build/native-manifest.txt; then
    echo "Legacy backend entered native manifest" >&2
    exit 1
fi
make -s -C "$donor" -f "$root/Makefile.native" ARCH= native-asset-manifest > build/native-asset-manifest.txt
python3 tools/native_asset_pack.py census --donor "$donor" --manifest build/native-asset-manifest.txt --cc "$AARCH64_CC"
python3 -m py_compile tools/build_native.py tools/native_*.py

# AArch64 cross-object fixtures and synthetic private/reference ELF pairs.
# Tests create temporary directories; no real game payloads or binary uploads.
python3 tests/native-asset-pack.py
python3 tests/native-payload-deps.py
for test in native-link-map native-external-data native-external-layout native-external-reserve native-inline-reserve native-external-gfx native-external-load native-external-diagnostic; do
    printf '\n=== %s ===\n' "$test"
    sh "tests/$test.sh"
done
printf '\n%s\n' 'PASS: consolidation ROM-free link, layout, Gfx and external-data regressions'
