#!/usr/bin/env bash
# Phase-3 offline microkernel parity + host benchmark runner.
# Rebuilds copies of the Phase-2 prototypes with the Phase-3 AArch64 toolchain
# and runs them under qemu-aarch64 (parity only; qemu is NOT Cortex-A55 time).
# Originals in the Phase-2 audit tree are never modified.
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
EXP="$ROOT/experiments/phase3_cpu"
KER="$EXP/kernels"
OUT="$EXP/build/kernels"
LOG="$EXP/microkernel_results.txt"
TC=${RGDS_TOOLCHAIN:-/home/luiz/dev/oot-rgds-phase3/sdk/toolchain/bin}
CC="$TC/aarch64-buildroot-linux-gnu-gcc"
NM="$TC/aarch64-buildroot-linux-gnu-nm"
SIZE="$TC/aarch64-buildroot-linux-gnu-size"
QEMU=${QEMU_AARCH64:-qemu-aarch64}
DONOR=${RGDS_DONOR:-/home/luiz/dev/oot-rgds-audit-phase2-20261225/repos/donor-exp}
HOST_CC=${HOST_CC:-gcc}

mkdir -p "$OUT"
: > "$LOG"
{
  echo "# Phase-3 offline microkernels ($(date -u +%Y-%m-%dT%H:%M:%SZ))"
  echo "root=$ROOT"
  echo "toolchain=$("$CC" --version | head -1)"
  echo "qemu=$("$QEMU" --version | head -1)  # parity only; NOT A55 timing"
  echo
} | tee -a "$LOG"

run_qemu() {
  local name=$1 bin=$2
  local out
  out=$("$QEMU" "$bin" 2>&1)
  printf '%s: %s\n' "$name" "$out" | tee -a "$LOG"
}

BASE="-march=armv8-a -O2 -g -static -std=gnu11"
A55="-march=armv8-a -mtune=cortex-a55 -O2 -g -static -std=gnu11"
MEMO_INC="-DPORT_RGDS_NATIVE -D_LANGUAGE_C -DF3DEX_GBI_2 -fno-strict-aliasing -funsigned-char -fno-pie -I$ROOT/port -I$ROOT/port/abi -I$DONOR/include -I$DONOR/port/include -I$DONOR/port/src -I$DONOR/port/src/gfx -I$DONOR/port/src/gfx/PR -I$ROOT/contracts/sdl2 -include $ROOT/port/native_platform_abi.h"

# 1. Decoders, pack, audio: compile both base and mtune=a55, run parity under QEMU.
for stem in decode_neon pack_bench audio_kernels material_memo; do
  extra=""
  if [ "$stem" = material_memo ]; then extra="$MEMO_INC"; fi
  # shellcheck disable=SC2086
  "$CC" $BASE $extra "$KER/$stem.c" -o "$OUT/${stem}_base"
  # shellcheck disable=SC2086
  "$CC" $A55 $extra "$KER/$stem.c" -o "$OUT/${stem}_a55"
  run_qemu "${stem}_base(qemu)" "$OUT/${stem}_base"
  run_qemu "${stem}_a55(qemu)" "$OUT/${stem}_a55"
done

# 2. ranges_cache: host x86-64 timing is algorithmic only; qemu AArch64 parity.
"$HOST_CC" -O2 -no-pie -std=gnu11 "$KER/ranges_cache.c" -o "$OUT/ranges_cache_host"
printf 'ranges_cache_host(x86-64 --bench-fast):\n' | tee -a "$LOG"
"$OUT/ranges_cache_host" --bench-fast | tee -a "$LOG"
"$CC" $BASE "$KER/ranges_cache.c" -o "$OUT/ranges_cache_base"
"$CC" $A55 "$KER/ranges_cache.c" -o "$OUT/ranges_cache_a55"
printf 'ranges_cache_base(qemu --bench-fast; qemu timing is NOT A55):\n' | tee -a "$LOG"
"$QEMU" "$OUT/ranges_cache_base" --bench-fast | tee -a "$LOG"
printf 'ranges_cache_a55(qemu --bench-fast; qemu timing is NOT A55):\n' | tee -a "$LOG"
"$QEMU" "$OUT/ranges_cache_a55" --bench-fast | tee -a "$LOG"

# 3. Real repo header pack probe: parity with macro 0 and 1, static sizes.
printf '\n# pack_header_probe (real port/rgds_replay_vertices.h)\n' | tee -a "$LOG"
for def in 0 1; do
  for tune in base a55; do
    if [ "$tune" = base ]; then f="-march=armv8-a"; else f="-march=armv8-a -mtune=cortex-a55"; fi
    # shellcheck disable=SC2086
    "$CC" $f -O2 -g -static -std=gnu11 -I"$ROOT/port" \
      -DRGDS_P6_VERTEX_PACK=$def "$KER/pack_header_probe.c" -o "$OUT/pack_header_${tune}_def${def}"
    run_qemu "pack_header_${tune}_def${def}(qemu)" "$OUT/pack_header_${tune}_def${def}"
  done
done
OBJDUMP="$TC/aarch64-buildroot-linux-gnu-objdump"
for def in 0 1; do
  for tune in base a55 os; do
    if [ "$tune" = base ]; then f="-march=armv8-a -O2"; elif [ "$tune" = a55 ]; then f="-march=armv8-a -mtune=cortex-a55 -O2"; else f="-march=armv8-a -mtune=cortex-a55 -Os"; fi
    obj="$OUT/pack_header_${tune}_def${def}.o"
    # shellcheck disable=SC2086
    "$CC" $f -g -std=gnu11 -I"$ROOT/port" -DRGDS_P6_VERTEX_PACK=$def \
      -c "$KER/pack_header_probe.c" -o "$obj"
    printf 'pack_header_probe %s def%d object function sizes/instructions:\n' "$tune" "$def" | tee -a "$LOG"
    "$NM" --print-size --size-sort "$obj" | grep -E ' (wrap_reference|wrap_specialized|wrap_selected)$' | tee -a "$LOG"
    for fn in wrap_reference wrap_specialized wrap_selected; do
      addr_size=$("$NM" --print-size "$obj" | awk -v f="$fn" '$4==f {print $1, $2; exit}')
      if [ -z "$addr_size" ]; then continue; fi
      read -r addr size <<< "$addr_size"
      lo=$((16#$addr)); hi=$((lo + 16#$size))
      ins=$("$OBJDUMP" -d -j .text --no-show-raw-insn \
            --start-address="0x$(printf '%x' "$lo")" --stop-address="0x$(printf '%x' "$hi")" "$obj" \
            | grep -cE '^[[:space:]]*[0-9a-f]+:' || true)
      printf '  %s instructions=%s\n' "$fn" "$ins" | tee -a "$LOG"
    done
  done
done

echo
echo "results written to $LOG"
