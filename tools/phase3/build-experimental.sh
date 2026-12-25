#!/usr/bin/env bash
# Compila native-romfree-player do worktree atual (branch experimental/Fase III)
# com plan ROM-free novo (preparado sem rede via tools/native_romfree_build.py prepare).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=/dev/null
source "$SCRIPT_DIR/common.sh"

usage() { cat <<'EOF'
Uso: tools/phase3/build-experimental.sh [opções]
  --worktree DIR       worktree a compilar (default: worktree deste script)
  --donor DIR          donor pinado (default: $P3_ROOT/repo/donor)
  --plan DIR           diretório do plan novo; se ausente/não existir, é preparado
                       (default: $P3_ROOT/work/romfree-plan-exp-<timestamp>)
  --reuse-plan         permite reutilizar plan existente (default: exige plan novo)
  --log-dir DIR        logs (default: $P3_ROOT/logs)
  --output-dir DIR     copia runtime.fixed/runtime.map/link-report.json ao final
  --clean              remove $DONOR/build/rgds-romfree antes de compilar
  -j N, --jobs N       jobs (default 4; máximo padrão 6)
  --dry-run            imprime o que seria feito, sem compilar/escrever plan
  --help               esta ajuda
Sem rede. A compilação escreve objetos em $DONOR/build/rgds-romfree.
EOF
}
PLAN_ARG=""
REUSE_PLAN=0
CLEAN_BUILD=0
DRY_RUN=0
OUTPUT_DIR=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    --help|-h) usage; exit 0 ;;
    --worktree) WORKTREE="$2"; shift 2 ;;
    --donor) DONOR="$2"; shift 2 ;;
    --plan) PLAN_ARG="$2"; shift 2 ;;
    --reuse-plan) REUSE_PLAN=1; shift ;;
    --log-dir) LOG_DIR="$2"; shift 2 ;;
    --output-dir) OUTPUT_DIR="$2"; shift 2 ;;
    --clean) CLEAN_BUILD=1; shift ;;
    -j|--jobs) JOBS="$2"; shift 2 ;;
    --dry-run) DRY_RUN=1; shift ;;
    *) echo "Opção desconhecida: $1" >&2; usage >&2; exit 2 ;;
  esac
done
phase3_init
phase3_check_toolchain
phase3_check_donor "$DONOR"
phase3_require_file "Makefile.native" "$WORKTREE/Makefile.native"
WT_HEAD="$(git -C "$WORKTREE" rev-parse HEAD 2>/dev/null || echo unknown)"

PREPARE_PLAN=0
if [[ -n "$PLAN_ARG" ]]; then
  PLAN_EXPERIMENTAL="$PLAN_ARG"
  if [[ -e "$PLAN_EXPERIMENTAL" ]]; then
    if [[ "$REUSE_PLAN" -ne 1 ]]; then
      echo "ERRO: plan já existe ($PLAN_EXPERIMENTAL); para plan novo use outro --plan ou --reuse-plan." >&2
      exit 1
    fi
  else
    PREPARE_PLAN=1
  fi
else
  PLAN_EXPERIMENTAL="$P3_ROOT/work/romfree-plan-exp-$RUN_ID"
  PREPARE_PLAN=1
fi
PLAYER_DIR="$DONOR/build/rgds-romfree/player"
MAKE_CMD=(make -C "$DONOR" -f "$WORKTREE/Makefile.native" -j"$JOBS"
  RGDS_ROMFREE=1 RGDS_ASSET_PLAN="$PLAN_EXPERIMENTAL" TARGET_PAGE_SIZE="$TARGET_PAGE_SIZE"
  RGDS_PRIVATE_AUTOSAVE=0 PHASE3_LIBDRM_INC="$SDK_ROOT/libdrm" CC="$CC" OBJCOPY="$OBJCOPY"
  SDL_CFLAGS="$SDL_CFLAGS" SDL_LIBS="$SDL_LIBS" native-romfree-player)
PREP_CMD=("$PYTHON" "$WORKTREE/tools/native_romfree_build.py" prepare
  --donor "$DONOR" --plan "$PLAN_EXPERIMENTAL" --cc "$CC")

if [[ "$DRY_RUN" -eq 1 ]]; then
  echo "[dry-run] worktree=$WORKTREE ($WT_HEAD) donor=$DONOR jobs=$JOBS"
  if [[ "$PREPARE_PLAN" -eq 1 ]]; then
    printf '[dry-run] preparar plan:'; printf ' %q' "${PREP_CMD[@]}"; printf '\n'
  fi
  printf '[dry-run] compilar:'; printf ' %q' "${MAKE_CMD[@]}"; printf '\n'
  echo "[dry-run] saída: $PLAYER_DIR"
  [[ -n "$OUTPUT_DIR" ]] && echo "[dry-run] cópia: $OUTPUT_DIR"
  exit 0
fi

mkdir -p "$LOG_DIR"
LOG_FILE="$LOG_DIR/build-experimental-$RUN_ID.log"
{
  echo "# Fase III build experimental"
  echo "# data: $(date -Iseconds)"
  echo "# worktree: $WORKTREE ($WT_HEAD)"
  echo "# donor: $DONOR"
  echo "# plan: $PLAN_EXPERIMENTAL"
  echo "# jobs: $JOBS"
} > "$LOG_FILE"

if [[ "$PREPARE_PLAN" -eq 1 ]]; then
  echo "== preparando plan novo em $PLAN_EXPERIMENTAL =="
  set +e
  "${PREP_CMD[@]}" >> "$LOG_FILE" 2>&1
  rc=$?
  set -e
  echo "PLAN_PREPARE_RC=$rc" >> "$LOG_FILE"
  if [[ "$rc" -ne 0 ]]; then
    echo "ERRO: preparação do plan falhou (rc=$rc); ver $LOG_FILE" >&2
    tail -25 "$LOG_FILE" >&2 || true
    exit "$rc"
  fi
fi
phase3_check_plan "$PLAN_EXPERIMENTAL"

if [[ -e "$PLAYER_DIR" ]]; then
  if [[ "$CLEAN_BUILD" -eq 1 ]]; then
    echo "AVISO: --clean remove $DONOR/build/rgds-romfree"
    rm -rf "$DONOR/build/rgds-romfree"
  else
    echo "ERRO: $PLAYER_DIR já existe; use --clean." >&2
    exit 1
  fi
fi
echo "== build-experimental: worktree=$WORKTREE ($WT_HEAD), plan=$PLAN_EXPERIMENTAL, jobs=$JOBS =="
if ! make_romfree_player "$WORKTREE" "$DONOR" "$PLAN_EXPERIMENTAL" "$LOG_FILE"; then
  echo "ERRO: build-experimental falhou; ver $LOG_FILE" >&2
  tail -30 "$LOG_FILE" >&2 || true
  exit 1
fi
cp "$PLAYER_DIR/link-report.json" "$LOG_DIR/build-experimental-$RUN_ID.link-report.json"
if [[ -n "$OUTPUT_DIR" ]]; then
  mkdir -p "$OUTPUT_DIR"
  cp "$PLAYER_DIR/runtime.fixed" "$PLAYER_DIR/runtime.map" "$PLAYER_DIR/link-report.json" "$OUTPUT_DIR/"
fi
echo "PASS: build-experimental OK"
echo "  log: $LOG_FILE"
echo "  plan: $PLAN_EXPERIMENTAL"
echo "  player: $PLAYER_DIR"
echo "  runtime.fixed sha256: $(phase3_sha256 "$PLAYER_DIR/runtime.fixed")"
echo "  link-report: $PLAYER_DIR/link-report.json"
[[ -n "$OUTPUT_DIR" ]] && echo "  cópia: $OUTPUT_DIR"
