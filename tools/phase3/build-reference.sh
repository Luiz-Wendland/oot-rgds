#!/usr/bin/env bash
# Compila native-romfree-player da baseline (commit 187bb92) com plan baseline
# e preserva runtime.fixed/runtime.map/link-report.json em reference/baseline-player.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=/dev/null
source "$SCRIPT_DIR/common.sh"

usage() { cat <<'EOF'
Uso: tools/phase3/build-reference.sh [opções]
  --worktree DIR         worktree baseline (default: $P3_ROOT/repo se existir, senão este script)
  --donor DIR            donor pinado (default: $P3_ROOT/repo/donor)
  --plan DIR             plan baseline (default: $P3_ROOT/work/romfree-plan-baseline)
  --log-dir DIR          logs (default: $P3_ROOT/logs)
  --reference-out DIR    destino preservado (default: $P3_ROOT/reference/baseline-player)
  --update-reference     sobrescreve reference-out após backup timestamped
  --clean                remove $DONOR/build/rgds-romfree antes de compilar (player dir não pode existir)
  -j N, --jobs N         jobs (default 4; máximo padrão 6)
  --dry-run              imprime o comando make e caminhos, sem compilar/escrever
  --help                 esta ajuda
Requer toolchain/SDL/donor/plan locais (sem rede). Não edita fontes nem donor além de build/.
EOF
}
REFERENCE_OUT=""
UPDATE_REF=0
CLEAN_BUILD=0
DRY_RUN=0
EXPLICIT_WORKTREE=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --help|-h) usage; exit 0 ;;
    --worktree) WORKTREE="$2"; EXPLICIT_WORKTREE=1; shift 2 ;;
    --donor) DONOR="$2"; shift 2 ;;
    --plan) PLAN_BASELINE="$2"; shift 2 ;;
    --log-dir) LOG_DIR="$2"; shift 2 ;;
    --reference-out) REFERENCE_OUT="$2"; shift 2 ;;
    --update-reference) UPDATE_REF=1; shift ;;
    --clean) CLEAN_BUILD=1; shift ;;
    -j|--jobs) JOBS="$2"; shift 2 ;;
    --dry-run) DRY_RUN=1; shift ;;
    *) echo "Opção desconhecida: $1" >&2; usage >&2; exit 2 ;;
  esac
done
if [[ "$EXPLICIT_WORKTREE" -eq 0 && -d "${P3_ROOT:-$DEFAULT_WORKTREE}/repo/Makefile.native" ]]; then
  WORKTREE="${P3_ROOT:-$DEFAULT_WORKTREE}/repo"
fi
phase3_init
REFERENCE_OUT="${REFERENCE_OUT:-$P3_ROOT/reference/baseline-player}"

phase3_check_toolchain
phase3_check_donor "$DONOR"
phase3_check_plan "$PLAN_BASELINE"
phase3_require_file "Makefile.native" "$WORKTREE/Makefile.native"

WT_HEAD="$(git -C "$WORKTREE" rev-parse HEAD 2>/dev/null || echo unknown)"
if [[ "$WT_HEAD" != "$BASELINE_FULL" ]]; then
  echo "ERRO: build-reference exige o worktree da baseline $BASELINE_FULL (atual=$WT_HEAD); use um checkout/worktree da baseline (ex.: git worktree add work/wt-baseline $BASELINE_FULL) ou o build experimental para HEAD." >&2
  exit 2
fi
MAKE_CMD=(make -C "$DONOR" -f "$WORKTREE/Makefile.native" -j"$JOBS"
  RGDS_ROMFREE=1 RGDS_ASSET_PLAN="$PLAN_BASELINE" TARGET_PAGE_SIZE="$TARGET_PAGE_SIZE"
  RGDS_PRIVATE_AUTOSAVE=0 CC="$CC" OBJCOPY="$OBJCOPY"
  SDL_CFLAGS="$SDL_CFLAGS" SDL_LIBS="$SDL_LIBS" native-romfree-player)
PLAYER_DIR="$DONOR/build/rgds-romfree/player"

if [[ "$DRY_RUN" -eq 1 ]]; then
  echo "[dry-run] worktree=$WORKTREE ($WT_HEAD)"
  echo "[dry-run] donor=$DONOR"
  echo "[dry-run] plan=$PLAN_BASELINE"
  echo "[dry-run] jobs=$JOBS page_size=$TARGET_PAGE_SIZE"
  printf '[dry-run] comando:'; printf ' %q' "${MAKE_CMD[@]}"; printf '\n'
  echo "[dry-run] saída: $PLAYER_DIR/{runtime.fixed,runtime.map,link-report.json}"
  echo "[dry-run] preservação: $REFERENCE_OUT (existente=$( [[ -d "$REFERENCE_OUT" ]] && echo sim || echo nao ))"
  exit 0
fi

if [[ -e "$PLAYER_DIR" ]]; then
  if [[ "$CLEAN_BUILD" -eq 1 ]]; then
    echo "AVISO: --clean remove $DONOR/build/rgds-romfree (somente artefatos de build)"
    rm -rf "$DONOR/build/rgds-romfree"
  else
    echo "ERRO: $PLAYER_DIR já existe (o alvo nativo exige diretório novo). Use --clean ou remova o build antigo." >&2
    exit 1
  fi
fi
mkdir -p "$LOG_DIR" "$(dirname "$REFERENCE_OUT")"
LOG_FILE="$LOG_DIR/build-reference-$RUN_ID.log"
echo "== build-reference: worktree=$WORKTREE ($WT_HEAD), donor=$DONOR, plan=$PLAN_BASELINE, jobs=$JOBS =="
if ! make_romfree_player "$WORKTREE" "$DONOR" "$PLAN_BASELINE" "$LOG_FILE"; then
  echo "ERRO: build-reference falhou; ver $LOG_FILE" >&2
  tail -30 "$LOG_FILE" >&2 || true
  exit 1
fi
for f in runtime.fixed runtime.map link-report.json; do
  phase3_require_file "$f" "$PLAYER_DIR/$f"
done
cp "$PLAYER_DIR/link-report.json" "$LOG_DIR/build-reference-$RUN_ID.link-report.json"
RUNTIME_SHA="$(phase3_sha256 "$PLAYER_DIR/runtime.fixed")"
REPORT_SHA="$(phase3_sha256 "$PLAYER_DIR/link-report.json")"
if [[ ! -e "$REFERENCE_OUT" ]]; then
  mkdir -p "$REFERENCE_OUT"
  umask 077
  cp "$PLAYER_DIR/runtime.fixed" "$PLAYER_DIR/runtime.map" "$PLAYER_DIR/link-report.json" "$REFERENCE_OUT/"
  echo "Referência instalada em $REFERENCE_OUT"
elif [[ "$UPDATE_REF" -eq 1 ]]; then
  BACKUP="${REFERENCE_OUT}.bak-$RUN_ID"
  cp -a "$REFERENCE_OUT" "$BACKUP"
  cp "$PLAYER_DIR/runtime.fixed" "$PLAYER_DIR/runtime.map" "$PLAYER_DIR/link-report.json" "$REFERENCE_OUT/"
  echo "Referência atualizada; backup em $BACKUP"
else
  SAME=1
  for f in runtime.fixed runtime.map link-report.json; do
    if ! cmp -s "$PLAYER_DIR/$f" "$REFERENCE_OUT/$f"; then SAME=0; fi
  done
  if [[ "$SAME" -eq 1 ]]; then
    echo "Referência existente preservada: idêntica byte-a-byte ($REFERENCE_OUT)"
  else
    REBUILD="$REFERENCE_OUT/rebuild-$RUN_ID"
    mkdir -p "$REBUILD"
    umask 077
    cp "$PLAYER_DIR/runtime.fixed" "$PLAYER_DIR/runtime.map" "$PLAYER_DIR/link-report.json" "$REBUILD/"
    echo "AVISO: rebuild difere da referência existente; preservada em $REFERENCE_OUT, novo em $REBUILD (use --update-reference para substituir)."
  fi
fi
echo "PASS: build-reference OK"
echo "  log: $LOG_FILE"
echo "  runtime.fixed: $RUNTIME_SHA ($(stat -c%s "$PLAYER_DIR/runtime.fixed") bytes)"
echo "  link-report: $REPORT_SHA"
echo "  player: $PLAYER_DIR"
