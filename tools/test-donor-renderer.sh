#!/usr/bin/env bash
# The caller provides a disposable donor checkout with the patch stack applied.
# No source extraction, ROM, or platform emulation.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
donor="$(cd "${1:?provide patched donor checkout}" && pwd)"
pin=2e5f586466b95fd64eb82914a1fc5e83e3de3f94
git -C "$donor" merge-base --is-ancestor "$pin" HEAD
# Build from the caller's patched source. Later patches may replace the
# context of early hunks; the compiled fixture verifies the actual renderer.
git -C "$donor" apply --reverse --check "$repo/patches/0001-donor-guard-citro3d-replay.patch"
git -C "$donor" apply --reverse --check "$repo/patches/0003-donor-gbi-packet-width.patch"
git -C "$donor" apply --reverse --check "$repo/patches/0004-donor-matrix-abi.patch"
git -C "$donor" apply --reverse --check "$repo/patches/0006-donor-interpolation-tags.patch"
mkdir -p "$repo/build/donor-p0"
cc="${CC:-cc}"
incs=(-I"$donor/port/src/gfx" -I"$donor/port/include" -I"$donor/include" -I"$repo/port")
defs=(-D_LANGUAGE_C -DF3DEX_GBI_2 -DPORT_RGDS_NATIVE)
flags=(-std=gnu11 -O2 -g -fno-strict-aliasing -funsigned-char)
# Do not silence unresolved symbols or force __3DS__ / linker GC to hide them.
"$cc" "${flags[@]}" "${defs[@]}" "${incs[@]}" -c "$donor/port/src/gfx/gfx_pc.c" -o "$repo/build/donor-p0/gfx_pc.o"
if nm -u "$repo/build/donor-p0/gfx_pc.o" | grep -E 'gfx_citro3d_|svc[A-Z]|Port3ds_'; then
    echo "unexpected 3DS dependency in real donor interpreter" >&2
    exit 1
fi
# Compile the original matrix implementation in the donor's freestanding
# world, like Makefile.3ds. Do not mix N64 libc declarations with glibc.
# The native pointer and size_t widths here follow the LP64 toolchain.
gcc_inc=$("$cc" -print-file-name=include)
"$cc" -std=gnu90 -O2 -g -fno-builtin -fno-strict-aliasing -funsigned-char \
    -nostdinc -isystem "$gcc_inc" "${defs[@]}" -DCOMPILER_GCC -DNON_MATCHING -DAVOID_UB \
    -D_MIPS_SZINT=32 -D_MIPS_SZLONG=64 -D_MIPS_SZPTR=64 \
    "${incs[@]}" -I"$donor/include/libc" \
    -c "$donor/src/libultra/gu/mtxutil.c" -o "$repo/build/donor-p0/mtxutil.o"
sdl_flags=()
sdl_libs=()
read -r -a sdl_flags <<< "$(pkg-config --cflags sdl2)"
read -r -a sdl_libs <<< "$(pkg-config --libs sdl2)"
# Compile actual game-loop bridge and entry against the pinned donor OSTask/Gfx headers.
"$cc" "${flags[@]}" "${defs[@]}" "${incs[@]}" "${sdl_flags[@]}" -c "$repo/port/banana_game_loop.c" -o "$repo/build/donor-p0/banana_game_loop.o"
"$cc" "${flags[@]}" "${defs[@]}" "${incs[@]}" "${sdl_flags[@]}" -c "$repo/port/banana_main.c" -o "$repo/build/donor-p0/banana_main.o"
# Reuse the real GBI/matrix objects for an isolated shader-only A/B.
# No SDK, game asset, ROM or additional interpreter checkout.
compile_fixture(){
    local output="$1";shift
    "$cc" "${flags[@]}" "${defs[@]}" "${incs[@]}" "${sdl_flags[@]}" -DRGDS_HOST_SHADER_AUDIT=1 "$@" \
        "$repo/tests/donor_renderer_fixture.c" "$donor/port/src/jpeg_port.c" "$donor/port/src/zbuffer_port.c" "${RGDS_DONOR_OBJECT:-$repo/build/donor-p0/gfx_pc.o}" \
        "$repo/build/donor-p0/mtxutil.o" "$repo/port/native_vrom.c" "$repo/port/native_vrom_lookup.c" "$repo/port/native_texture_order.c" "$donor/port/src_gen/u32_asset_ranges.c" \
        "$repo/port/dobra_frame.c" "$repo/port/gfx_rgds_gles.c" "$repo/port/rgds_shader_source.c" "$repo/port/rgds_texture_resources.c" "$repo/port/rgds_replay_record.c" "$repo/port/rgds_replay_state.c" "$repo/port/rgds_compositor.c" "$repo/port/rgds_render_targets.c" "$repo/port/rgds_panel.c" "$repo/port/banana_platform.c" "$repo/port/platform_identity.c" "$repo/port/platform_controller.c" "$repo/port/platform_evdev.c" "$repo/port/platform_lifecycle.c" "$repo/port/platform_display.c" "$repo/port/platform_settings.c" "$repo/port/platform_ui.c" "$repo/port/banana_audio.c" "$repo/port/rgds_settings.c" "$repo/port/rgds_settings_store.c" "$repo/port/rgds_settings_panel.c" "$repo/port/perf_overlay.c" \
        "${sdl_libs[@]}" -lm -o "$output"
}
run_fixture(){
    local binary="$1" visual="$2" shaders="$3"
    mkdir -p "$visual"
    RGDS_P2_SHADER_DUMP_DIR="$shaders" RGDS_TEST_ROOM_JPEG="$repo/build/donor-p0/room.jpg" RGDS_VISUAL_REPORT_DIR="$visual" SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy \
        SDL_VIDEO_GL_DRIVER="${SDL_TEST_GL_DRIVER:-libGL.so.1}" EGL_PLATFORM=surfaceless \
        LIBGL_ALWAYS_SOFTWARE=1 "$binary"
}
python3 "$repo/tests/generate-room-jpeg.py" "$repo/build/donor-p0/room.jpg"
compile_fixture "$repo/build/donor-p0/fixture"
run_fixture "$repo/build/donor-p0/fixture" "$repo/build/donor-p0/visual" "${RGDS_P2_SHADER_DUMP_DIR:-}"
if [[ "${RGDS_P2_SHADER_COMPARE:-0}" == 1 ]]; then
    : "${RGDS_P2_SHADER_DUMP_DIR:?provide optimized shader dump directory}"
    refdir="$repo/build/p2-shaders/reference"
    mkdir -p "$refdir"
    compile_fixture "$repo/build/donor-p0/fixture-alpha-reference" -DRGDS_P2_DEFER_ALPHA_TEXTURES=0
    run_fixture "$repo/build/donor-p0/fixture-alpha-reference" "$repo/build/donor-p0/visual-reference" "$refdir"
    for pose in 0 3; do
        for ext in rgba d24; do
            test -s "$repo/build/donor-p0/visual/p235-alpha-$pose.$ext"
            cmp "$repo/build/donor-p0/visual/p235-alpha-$pose.$ext" "$repo/build/donor-p0/visual-reference/p235-alpha-$pose.$ext"
        done
    done
    diff -r "$repo/build/donor-p0/visual" "$repo/build/donor-p0/visual-reference"
    echo "PASS: isolated first-alpha sample order switch, full canonical RGBA/D24 and all donor visual artifacts identical"
fi

if [[ "${RGDS_P2_TMEM_COMPARE:-0}" == 1 ]]; then
    "$cc" "${flags[@]}" "${defs[@]}" "${incs[@]}" -DRGDS_P2_DEFER_TMEM_GATHER=0 \
        -c "$donor/port/src/gfx/gfx_pc.c" -o "$repo/build/donor-p0/gfx_pc_tmem_reference.o"
    RGDS_DONOR_OBJECT="$repo/build/donor-p0/gfx_pc_tmem_reference.o" \
        compile_fixture "$repo/build/donor-p0/fixture-tmem-reference" -DRGDS_P2_DEFER_TMEM_GATHER=0
    run_fixture "$repo/build/donor-p0/fixture-tmem-reference" "$repo/build/donor-p0/visual-tmem-reference" ""
    diff -r "$repo/build/donor-p0/visual" "$repo/build/donor-p0/visual-tmem-reference"
    echo "PASS: isolated TMEM gather switch, all donor visual artifacts identical"
fi

# Isolated positive-only derived program lookup A/B, separate from
# the alpha and TMEM reference paths. No different shader equations.
if [[ "${RGDS_P2_VARIANT_COMPARE:-0}" == 1 ]]; then
    compile_fixture "$repo/build/donor-p0/fixture-variant-reference" -DRGDS_P2_DRAW_VARIANTS=0
    run_fixture "$repo/build/donor-p0/fixture-variant-reference" "$repo/build/donor-p0/visual-variant-reference" ""
    diff -r "$repo/build/donor-p0/visual" "$repo/build/donor-p0/visual-variant-reference"
    echo "PASS: isolated derived shader lookup switch, all donor visual artifacts identical"
fi

# Single variable: vertex pack kernel only. The donor, shader variants,
# draw order and all other feature switches stay identical.
if [[ "${RGDS_P6_PACK_COMPARE:-0}" == 1 ]]; then
    compile_fixture "$repo/build/donor-p0/fixture-vertex-pack" -DRGDS_P6_VERTEX_PACK=1
    run_fixture "$repo/build/donor-p0/fixture-vertex-pack" "$repo/build/donor-p0/visual-vertex-pack" ""
    diff -r "$repo/build/donor-p0/visual" "$repo/build/donor-p0/visual-vertex-pack"
    echo "PASS: isolated vertex pack switch, all donor visual artifacts identical"
fi

# Isolate the diagnostic itself. Same executable and graphics switches
# as the normal fixture; record counts are not gameplay performance.
if [[ "${RGDS_P6_CENSUS_COMPARE:-0}" == 1 ]]; then
    mkdir -p "$repo/build/p6-batch-census"
    RGDS_P6_BATCH_CENSUS=1 run_fixture "$repo/build/donor-p0/fixture" "$repo/build/donor-p0/visual-batch-census" "" \
        2>&1 | tee "$repo/build/p6-batch-census/donor.log"
    diff -r "$repo/build/donor-p0/visual" "$repo/build/donor-p0/visual-batch-census"
    grep '^\[p6-fixture-batch-census\] ' "$repo/build/p6-batch-census/donor.log" > "$repo/build/p6-batch-census/fixture-row.txt"
    test "$(wc -l < "$repo/build/p6-batch-census/fixture-row.txt")" -eq 1
    echo "PASS: isolated batch census diagnostic, all donor visual artifacts identical"
fi
