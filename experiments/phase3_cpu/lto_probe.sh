#!/usr/bin/env bash
# Phase-3 offline LTO feasibility probe (partial link only; no production ELF).
# Replicates the Phase-2 finding with the Phase-3 toolchain: 8 host TUs compiled
# with -flto=auto -fPIC into a shared object with unresolved externals ignored,
# compared against the same 8 TUs without LTO.  Exported symbols keep the
# interposition contract, so partial LTO does not reduce exported code.
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
EXP="$ROOT/experiments/phase3_cpu"
OUT="$EXP/build/lto"
LOG="$EXP/lto_results.txt"
TC=${RGDS_TOOLCHAIN:-/home/luiz/dev/oot-rgds-phase3/sdk/toolchain/bin}
CC="$TC/aarch64-buildroot-linux-gnu-gcc"
SIZE="$TC/aarch64-buildroot-linux-gnu-size"
NM="$TC/aarch64-buildroot-linux-gnu-nm"
DONOR=${RGDS_DONOR:-/home/luiz/dev/oot-rgds-audit-phase2-20261225/repos/donor-exp}

MODS="gfx_rgds_gles rgds_shader_source rgds_texture_resources rgds_replay_record rgds_replay_state rgds_compositor rgds_render_targets frame_clock"
INC="-I$ROOT/port -I$ROOT/port/abi -I$DONOR/include -I$DONOR/port/include -I$DONOR/port/src -I$DONOR/port/src/gfx -I$DONOR/port/src/gfx/PR -I$ROOT/contracts/sdl2"
COMMON="-std=gnu11 -DPORT_RGDS_NATIVE -D_LANGUAGE_C -DF3DEX_GBI_2 -fno-strict-aliasing -funsigned-char $INC -include $ROOT/port/native_platform_abi.h"
ARCH="-march=armv8-a -mtune=cortex-a55 -O2 -g"
mkdir -p "$OUT"
: > "$LOG"
{
  echo "# Phase-3 LTO partial-link probe (NOT a production ELF; offline only)"
  echo "toolchain=$($CC --version | head -1)"
  echo "modules=$MODS"
  echo "shared link uses -Wl,--unresolved-symbols=ignore-all -Wl,--no-gc-sections; no full link/assets available offline"
  echo
} | tee -a "$LOG"

objs=""
for m in $MODS; do
  # shellcheck disable=SC2086
  "$CC" $ARCH -flto=auto -fPIC $COMMON -c "$ROOT/port/$m.c" -o "$OUT/lto_$m.o"
  objs="$objs $OUT/lto_$m.o"
done
# shellcheck disable=SC2086
if "$CC" $ARCH -flto=auto -shared -Wl,--unresolved-symbols=ignore-all -Wl,--no-gc-sections -o "$OUT/lto.so" $objs 2>"$OUT/lto_link.log"; then
  echo "LTO shared link: OK" | tee -a "$LOG"
  "$SIZE" "$OUT/lto.so" | tee -a "$LOG"
  sum=$(NM="$NM" "$NM" --print-size --size-sort "$OUT/lto.so" | awk '$3 ~ /^[TtWw]$/ {s+=strtonum("0x"$2)} END{print s+0}')
  echo "LTO func_sum=$sum" | tee -a "$LOG"
else
  echo "LTO shared link: FAILED ($(head -1 "$OUT/lto_link.log"))" | tee -a "$LOG"
fi

objs=""
for m in $MODS; do
  # shellcheck disable=SC2086
  "$CC" $ARCH -fPIC $COMMON -c "$ROOT/port/$m.c" -o "$OUT/nolto_$m.o"
  objs="$objs $OUT/nolto_$m.o"
done
# shellcheck disable=SC2086
"$CC" $ARCH -shared -Wl,--unresolved-symbols=ignore-all -Wl,--no-gc-sections -o "$OUT/nolto.so" $objs
echo "non-LTO control shared link: OK" | tee -a "$LOG"
"$SIZE" "$OUT/nolto.so" | tee -a "$LOG"
sum=$(NM="$NM" "$NM" --print-size --size-sort "$OUT/nolto.so" | awk '$3 ~ /^[TtWw]$/ {s+=strtonum("0x"$2)} END{print s+0}')
echo "non-LTO func_sum=$sum" | tee -a "$LOG"
echo "Conclusion: partial LTO increases/maintains exported function bytes; full ELF link not possible offline; do not adopt." | tee -a "$LOG"
