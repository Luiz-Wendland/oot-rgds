#!/usr/bin/env bash
# Phase 3 KMS offline checks: host state-machine/GL-mock fixtures plus
# AArch64 object compilation of the opt-in KMS modules. Does not touch DRM,
# /dev/dri, the device, firmware or any installed library.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
SDK="${RGDS_PHASE3_SDK:-}"
if [[ -z "$SDK" ]]; then
  # P3_ROOT is exported by run_fidelity_gate.sh; honour it so a worktree that
  # lives outside the phase3 tree still finds the pinned SDK.
  for d in "$ROOT" "$ROOT/.." "$ROOT/../.." "${P3_ROOT:-}"; do
    [[ -n "$d" ]] || continue
    if [[ -d "$d/sdk/toolchain" ]]; then SDK="$(cd "$d/sdk" && pwd)"; break; fi
  done
fi
SDK="${SDK:-$ROOT/../sdk}"
CC="${RGDS_AARCH64_CC:-$SDK/toolchain/bin/aarch64-buildroot-linux-gnu-gcc}"
HOSTCC="${HOSTCC:-cc}"
OUT="${KMS_CHECK_OUT:-/tmp/opencode/p3-kms-check}"
mkdir -p "$OUT"

COMMON_INC=(-I"$ROOT/port" -I"$ROOT/contracts")
SDL_TEST_INC=(-I"$ROOT/contracts/sdl2")
DRM_INC=(-I"$SDK/libdrm" -I"$SDK/libdrm/include/drm")
# Without the pinned SDK, fall back to the host libdrm headers. On Arch and on
# Debian/Ubuntu, drm.h, drm_mode.h and drm_fourcc.h live in <include>/libdrm
# while xf86drm.h stays in <include>, so only <include>/libdrm is added. The
# SDK paths stay first, so CI images that ship the SDK keep using it.
if [[ ! -f "$SDK/libdrm/xf86drm.h" ]]; then
  for drm_dir in /usr/include/libdrm /usr/local/include/libdrm; do
    if [[ -f "$drm_dir/drm.h" ]]; then DRM_INC+=(-I"$drm_dir"); fi
  done
fi
WARN=(-std=c11 -Wall -Wextra -Werror -O2)
SAN=(-fsanitize=undefined -fno-sanitize-recover=undefined)

echo "== host: p3_present state machine fixture"
"$HOSTCC" "${WARN[@]}" "${SAN[@]}" "${COMMON_INC[@]}" \
    "$ROOT/port/p3_present.c" "$ROOT/tests/p3_present_fixture.c" \
    -o "$OUT/p3_present_fixture"
"$OUT/p3_present_fixture"

echo "== host: scanout target + compositor per-panel FBO fixture"
"$HOSTCC" "${WARN[@]}" "${COMMON_INC[@]}" \
    "$ROOT/port/rgds_render_targets.c" "$ROOT/port/rgds_compositor.c" \
    "$ROOT/port/panel_frame.c" "$ROOT/tests/p3_present_scanout_fixture.c" \
    -o "$OUT/p3_present_scanout_fixture"
"$OUT/p3_present_scanout_fixture"

echo "== host: p3_kms pure helper fixture (mock, no hardware)"
"$HOSTCC" "${WARN[@]}" "${SAN[@]}" "${COMMON_INC[@]}" "${SDL_TEST_INC[@]}" "${DRM_INC[@]}" \
    -DRGDS_P3_KMS_USE_LIBDRM_HEADERS \
    "$ROOT/port/p3_kms.c" "$ROOT/port/p3_present.c" "$ROOT/tests/p3_kms_fixture.c" \
    -o "$OUT/p3_kms_fixture"
"$OUT/p3_kms_fixture"

echo "== SDK: verify loader table names against exported symbols (nm -D)"
check_symbol() {
    local lib="$1" symbol="$2"
    if ! nm -D --defined-only "$lib" | awk '{print $NF}' | grep -Fxq "$symbol"; then
        echo "ERROR: $symbol not exported by $lib" >&2
        exit 1
    fi
}
DRM_SO="$(find "$SDK/rootfs/usr/lib" -maxdepth 1 -name 'libdrm.so.*' -type f | sort | head -1)"
GBM_SO="$(find "$SDK/rootfs/usr/lib" -maxdepth 1 -name 'libgbm.so.*' -type f | sort | head -1)"
EGL_SO="$(find "$SDK/rootfs/usr/lib" -maxdepth 1 -name 'libEGL.so.*' -type f | sort | head -1)"
[[ -n "$DRM_SO" && -n "$GBM_SO" && -n "$EGL_SO" ]]
for sym in drmSetClientCap drmSetMaster drmDropMaster drmModeGetResources \
    drmModeGetConnector drmModeGetPlane drmModeObjectGetProperties \
    drmModeGetProperty drmModeCreatePropertyBlob drmModeAddFB2WithModifiers \
    drmModeAddFB2 drmModeRmFB drmModeAtomicAlloc drmModeAtomicFree \
    drmModeAtomicAddProperty drmModeAtomicCommit; do check_symbol "$DRM_SO" "$sym"; done
for sym in gbm_create_device gbm_device_destroy gbm_bo_create_with_modifiers \
    gbm_bo_create gbm_bo_destroy gbm_bo_get_handle gbm_bo_get_stride \
    gbm_bo_get_modifier; do check_symbol "$GBM_SO" "$sym"; done
for sym in eglGetDisplay eglInitialize eglTerminate eglBindAPI eglChooseConfig \
    eglCreateContext eglDestroyContext eglMakeCurrent eglGetProcAddress \
    eglQueryString eglGetError eglCreateImage eglDestroyImage; do check_symbol "$EGL_SO" "$sym"; done

echo "== host: KMS display integration fixture (mock p3_kms/SDL/GLES)"
"$HOSTCC" "${WARN[@]}" "${SAN[@]}" -DRGDS_P3_KMS "${COMMON_INC[@]}" "${SDL_TEST_INC[@]}" \
    "$ROOT/port/platform_display.c" "$ROOT/port/p3_present.c" \
    "$ROOT/tests/p3_kms_display_fixture.c" \
    -o "$OUT/p3_kms_display_fixture"
"$OUT/p3_kms_display_fixture"

echo "== AArch64: compile KMS/display/target/compositor objects"
ARM_INC=("${COMMON_INC[@]}" -I"$SDK/SDL2/include" "${DRM_INC[@]}")
ARM_FLAGS=(-std=gnu11 -Wall -Wextra -Werror -O2 -fno-strict-aliasing -funsigned-char
           -DRGDS_P3_KMS -DRGDS_P3_KMS_USE_LIBDRM_HEADERS)
for src in p3_present p3_kms platform_display banana_platform rgds_render_targets \
           rgds_compositor gfx_rgds_gles; do
    "$CC" "${ARM_FLAGS[@]}" "${ARM_INC[@]}" -c "$ROOT/port/$src.c" -o "$OUT/$src.arm.o"
    echo "compiled port/$src.c -> $OUT/$src.arm.o"
done

echo "== AArch64: verify p3_kms.o adds no direct libdrm/libgbm/libEGL symbol deps"
if nm -u "$OUT/p3_kms.arm.o" | grep -Eiq '(^|[[:space:]])(drmMode|drmSet|drmDrop|gbm_|egl[A-Z])'; then
    echo "ERROR: direct KMS library symbol dependency in p3_kms.o" >&2
    exit 1
fi
echo "OK: all KMS library access is through runtime SDL_LoadObject pointers"
echo "PASS: Phase 3 KMS offline checks"
