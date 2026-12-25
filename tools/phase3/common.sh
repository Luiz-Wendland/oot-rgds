#!/usr/bin/env bash
# Helpers comuns aos scripts da Fase III (tooling reproduzível, sem rede).
# Uso: source tools/phase3/common.sh (não executar diretamente).
set -euo pipefail

P3_COMMON_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEFAULT_WORKTREE="$(cd "$P3_COMMON_DIR/../.." && pwd)"
DONOR_PIN="2e5f586466b95fd64eb82914a1fc5e83e3de3f94"
DONOR_BASE_TREE="d39a497172a977b08415267a320190f54729fa52"
BASELINE_COMMIT="187bb92"
BASELINE_FULL="187bb92e49466f5586a6da11594ab156d599702b"

find_p3_root() {
  local start="$1" d
  if [[ -n "${P3_ROOT:-}" ]]; then
    cd "$P3_ROOT" && pwd
    return 0
  fi
  d="$start"
  for _ in 1 2 3 4 5; do
    if [[ -d "$d/sdk/toolchain" && -d "$d/work" ]]; then
      cd "$d" && pwd
      return 0
    fi
    d="$(cd "$d/.." && pwd)"
  done
  echo "ERRO: não encontrei P3_ROOT (diretório com sdk/toolchain e work). Defina P3_ROOT=..." >&2
  return 1
}

# Inicializa variáveis com overrides por ambiente/argumentos já processados.
phase3_init() {
  P3_ROOT="$(find_p3_root "${P3_ROOT:-$DEFAULT_WORKTREE}")"
  WORKTREE="${WORKTREE:-$DEFAULT_WORKTREE}"
  WORKTREE="$(cd "$WORKTREE" && pwd)"
  SDK_ROOT="${SDK_ROOT:-$P3_ROOT/sdk}"
  TOOLCHAIN="${TOOLCHAIN:-$SDK_ROOT/toolchain}"
  TRIPLE_PREFIX="aarch64-buildroot-linux-gnu-"
  CC="${CC:-$TOOLCHAIN/bin/${TRIPLE_PREFIX}gcc}"
  OBJCOPY="${OBJCOPY:-$TOOLCHAIN/bin/${TRIPLE_PREFIX}objcopy}"
  READELF="${READELF:-$TOOLCHAIN/bin/${TRIPLE_PREFIX}readelf}"
  STRIP="${STRIP:-$TOOLCHAIN/bin/${TRIPLE_PREFIX}strip}"
  SDL_CFLAGS="${SDL_CFLAGS:--I$SDK_ROOT/SDL2/include}"
  SDL_LIBS="${SDL_LIBS:--L$SDK_ROOT/rootfs/usr/lib -Wl,-rpath-link,$SDK_ROOT/rootfs/usr/lib -l:libSDL2-2.0.so.0}"
  TARGET_PAGE_SIZE="${TARGET_PAGE_SIZE:-4096}"
  PLAN_BASELINE="${PLAN_BASELINE:-$P3_ROOT/work/romfree-plan-baseline}"
  if [[ -z "${DONOR:-}" ]]; then
    if [[ -d "$P3_ROOT/repo/donor/.git" ]]; then
      DONOR="$P3_ROOT/repo/donor"
    elif [[ -d "$WORKTREE/donor/.git" ]]; then
      DONOR="$WORKTREE/donor"
    else
      DONOR="$P3_ROOT/repo/donor"
    fi
  fi
  LOG_DIR="${LOG_DIR:-$P3_ROOT/logs}"
  PYTHON="${PYTHON:-python3}"
  JOBS="${JOBS:-4}"
  if ! [[ "$JOBS" =~ ^[0-9]+$ ]] || [[ "$JOBS" -lt 1 ]]; then
    echo "ERRO: jobs inválido: '$JOBS' (use inteiro >=1)" >&2; exit 2
  fi
  if [[ "$JOBS" -gt 6 && "${ALLOW_HIGH_JOBS:-0}" != "1" ]]; then
    echo "AVISO: jobs=$JOBS acima do limite padrão 6; usando 6 (defina ALLOW_HIGH_JOBS=1 para permitir)." >&2
    JOBS=6
  fi
  TS="$(date +%Y%m%d-%H%M%S)"
  RUN_ID="${RUN_ID:-$TS}"
}

phase3_require_file() {
  local label="$1" path="$2"
  if [[ ! -e "$path" ]]; then
    echo "ERRO: $label ausente: $path" >&2
    return 1
  fi
}

phase3_check_toolchain() {
  local missing=0 f
  for f in "$CC" "$OBJCOPY" "$READELF" "$STRIP" "$SDK_ROOT/SDL2/include/SDL.h" \
           "$SDK_ROOT/rootfs/usr/lib/libSDL2-2.0.so.0"; do
    if [[ ! -e "$f" ]]; then echo "ERRO: SDK ausente: $f" >&2; missing=1; fi
  done
  for f in "$SDK_ROOT/rootfs/usr/lib/libEGL.so.1" "$SDK_ROOT/rootfs/usr/lib/libGLESv2.so.2" \
           "$SDK_ROOT/rootfs/usr/lib/libdrm.so.2" "$SDK_ROOT/rootfs/usr/lib/libgbm.so.1"; do
    if [[ ! -e "$f" ]]; then echo "AVISO: biblioteca rootfs não encontrada: $f" >&2; fi
  done
  return "$missing"
}

phase3_check_donor() {
  local donor="$1"
  if [[ ! -d "$donor/.git" && ! -f "$donor/.git" ]]; then
    echo "ERRO: donor não é checkout git: $donor" >&2; return 1
  fi
  local head
  head="$(git -C "$donor" rev-parse HEAD 2>/dev/null || true)"
  if [[ "$head" != "$DONOR_PIN" ]]; then
    echo "ERRO: donor HEAD=$head difere do pin $DONOR_PIN" >&2; return 1
  fi
  if [[ -e "$donor/extracted" || -e "$donor/baseroms/ntsc-1.0/baserom.z64" || -e "$donor/baseroms/ntsc-1.0/baserom-decompressed.z64" || -e "$donor/build/ntsc-1.0" ]]; then
    echo "ERRO: donor contém entradas privadas proibidas (extracted/baserom/build/ntsc-1.0)" >&2; return 1
  fi
  if ! git -C "$donor" cat-file -e "${DONOR_BASE_TREE}^{tree}" 2>/dev/null; then
    echo "ERRO: donor não contém a BASE_TREE preparada $DONOR_BASE_TREE; rode tools/native_workspace.py prepare" >&2; return 1
  fi
  if ! git -C "$donor" diff --exit-code --quiet "$DONOR_BASE_TREE" -- 2>/dev/null; then
    echo "ERRO: donor difere da BASE_TREE preparada $DONOR_BASE_TREE; valide/limpe o donor (tools/native_workspace.py prepare) antes do build" >&2; return 1
  fi
}

phase3_check_plan() {
  local plan="$1" f
  for f in "$plan/plan.json" "$plan/payload.json" "$plan/layout.json" "$plan/romfree-inputs.stamp" \
           "$plan/reserve.s" "$plan/generated/3ds_segment_consts.h" "$plan/generated/rom_symbols.ld"; do
    if [[ ! -e "$f" ]]; then echo "ERRO: plan incompleto, faltando: $f" >&2; return 1; fi
  done
  if [[ ! -d "$plan/declarations" ]]; then echo "ERRO: plan sem declarações: $plan/declarations" >&2; return 1; fi
}

phase3_sha256() {
  [[ -f "$1" ]] && sha256sum "$1" | awk '{print $1}' || echo "-"
}

# make_romfree_player WORKTREE DONOR PLAN LOG
make_romfree_player() {
  local wt="$1" donor="$2" plan="$3" log="$4"
  {
    echo "# Fase III build ROM-free player"
    echo "# data: $(date -Iseconds)"
    echo "# worktree: $wt ($(git -C "$wt" rev-parse HEAD 2>/dev/null || echo unknown))"
    echo "# donor: $donor ($(git -C "$donor" rev-parse HEAD 2>/dev/null || echo unknown))"
    echo "# plan: $plan"
    echo "# jobs: $JOBS page_size: $TARGET_PAGE_SIZE"
    echo "# CC: $CC"
    echo "# SDL_CFLAGS: $SDL_CFLAGS"
    echo "# SDL_LIBS: $SDL_LIBS"
  } > "$log"
  set +e
  make -C "$donor" -f "$wt/Makefile.native" -j"$JOBS" \
    RGDS_ROMFREE=1 RGDS_ASSET_PLAN="$plan" TARGET_PAGE_SIZE="$TARGET_PAGE_SIZE" \
    RGDS_PRIVATE_AUTOSAVE=0 PHASE3_LIBDRM_INC="$SDK_ROOT/libdrm" \
    CC="$CC" OBJCOPY="$OBJCOPY" SDL_CFLAGS="$SDL_CFLAGS" SDL_LIBS="$SDL_LIBS" \
    native-romfree-player >> "$log" 2>&1
  local rc=$?
  set -e
  echo "BUILD_RC=$rc" >> "$log"
  return $rc
}
