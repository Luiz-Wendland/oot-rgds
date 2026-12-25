#!/usr/bin/env bash
# Executa bootstrap + build-reference + build-experimental em sequência.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=/dev/null
source "$SCRIPT_DIR/common.sh"

usage() { cat <<'EOF'
Uso: tools/phase3/build-all.sh [opções]
  --p3-root DIR       raiz P3 (exporta P3_ROOT)
  --worktree DIR      worktree experimental (default: este script)
  --ref-worktree DIR  worktree baseline para build-reference (default: script sem override)
  --donor DIR         donor pinado
  --plan-ref DIR      plan baseline
  --plan-exp DIR      plan experimental (novo; default timestamped)
  --reuse-plan        reutiliza --plan-exp existente
  --log-dir DIR       logs
  -j N, --jobs N      jobs (default 4; máximo padrão 6)
  --dry-run           repassa --dry-run aos builds (bootstrap só valida)
  --clean             limpa build/rgds-romfree no donor antes de cada build
  --help              esta ajuda
EOF
}
DRY_RUN=0
CLEAN=0
DONOR_ARG=""
PLAN_REF_ARG=""
WORKTREE_ARG=""
REF_WORKTREE_ARG=""
PLAN_EXP_ARG=""
REUSE_PLAN=0
LOG_DIR_ARG=""
JOBS_ARG=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    --help|-h) usage; exit 0 ;;
    --p3-root) export P3_ROOT="$2"; shift 2 ;;
    --worktree) WORKTREE_ARG="$2"; shift 2 ;;
    --ref-worktree) REF_WORKTREE_ARG="$2"; shift 2 ;;
    --donor) DONOR_ARG="$2"; shift 2 ;;
    --plan-ref) PLAN_REF_ARG="$2"; shift 2 ;;
    --plan-exp) PLAN_EXP_ARG="$2"; shift 2 ;;
    --reuse-plan) REUSE_PLAN=1; shift ;;
    --log-dir) LOG_DIR_ARG="$2"; shift 2 ;;
    -j|--jobs) JOBS_ARG="$2"; shift 2 ;;
    --dry-run) DRY_RUN=1; shift ;;
    --clean) CLEAN=1; shift ;;
    *) echo "Opção desconhecida: $1" >&2; usage >&2; exit 2 ;;
  esac
done
export P3_ROOT
phase3_init
BOOT_ARGS=()
REF_ARGS=()
EXP_ARGS=()
[[ -n "$WORKTREE_ARG" ]] && EXP_ARGS+=(--worktree "$WORKTREE_ARG")
[[ -n "$REF_WORKTREE_ARG" ]] && REF_ARGS+=(--worktree "$REF_WORKTREE_ARG")
if [[ -n "$DONOR_ARG" ]]; then
  BOOT_ARGS+=(--donor "$DONOR_ARG"); REF_ARGS+=(--donor "$DONOR_ARG"); EXP_ARGS+=(--donor "$DONOR_ARG")
fi
if [[ -n "$PLAN_REF_ARG" ]]; then
  BOOT_ARGS+=(--plan "$PLAN_REF_ARG"); REF_ARGS+=(--plan "$PLAN_REF_ARG")
fi
if [[ -n "$LOG_DIR_ARG" ]]; then
  BOOT_ARGS+=(--log-dir "$LOG_DIR_ARG"); REF_ARGS+=(--log-dir "$LOG_DIR_ARG"); EXP_ARGS+=(--log-dir "$LOG_DIR_ARG")
fi
if [[ -n "$JOBS_ARG" ]]; then
  BOOT_ARGS+=(-j "$JOBS_ARG"); REF_ARGS+=(-j "$JOBS_ARG"); EXP_ARGS+=(-j "$JOBS_ARG")
fi
if [[ -n "$WORKTREE_ARG" ]]; then BOOT_ARGS+=(--worktree "$WORKTREE_ARG"); fi
if [[ -n "$PLAN_EXP_ARG" ]]; then EXP_ARGS+=(--plan "$PLAN_EXP_ARG"); fi
if [[ "$REUSE_PLAN" -eq 1 ]]; then EXP_ARGS+=(--reuse-plan); fi
if [[ "$DRY_RUN" -eq 1 ]]; then REF_ARGS+=(--dry-run); EXP_ARGS+=(--dry-run); fi
if [[ "$CLEAN" -eq 1 ]]; then REF_ARGS+=(--clean); EXP_ARGS+=(--clean); fi
echo "== 1/3 bootstrap =="
bash "$SCRIPT_DIR/bootstrap.sh" "${BOOT_ARGS[@]}"
echo "== 2/3 build-reference =="
bash "$SCRIPT_DIR/build-reference.sh" "${REF_ARGS[@]}"
echo "== 3/3 build-experimental =="
bash "$SCRIPT_DIR/build-experimental.sh" "${EXP_ARGS[@]}"
echo "PASS: build-all concluído${DRY_RUN:+ (dry-run)}"
