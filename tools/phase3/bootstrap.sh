#!/usr/bin/env bash
# Valida toolchain/sysroot/SDL/donor/plan baseline e prepara o env reproduzível.
# Não baixa, não instala e não modifica donor nem o repositório.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=/dev/null
source "$SCRIPT_DIR/common.sh"

usage() { cat <<'EOF'
Uso: tools/phase3/bootstrap.sh [opções]
  --p3-root DIR      raiz P3 (default: detectar a partir do worktree/P3_ROOT)
  --worktree DIR     worktree do repositório (default: worktree deste script)
  --donor DIR        checkout donor pinado (default: $P3_ROOT/repo/donor)
  --plan DIR         plan ROM-free baseline (default: $P3_ROOT/work/romfree-plan-baseline)
  --log-dir DIR      diretório de logs (default: $P3_ROOT/logs)
  -j N               jobs (default 4; máximo padrão 6)
  --help             esta ajuda
Sem rede: apenas valida existência/hashes e grava logs/phase3-env.sh + logs/donor-plan-check.json.
EOF
}
while [[ $# -gt 0 ]]; do
  case "$1" in
    --help|-h) usage; exit 0 ;;
    --p3-root) P3_ROOT="$2"; shift 2 ;;
    --worktree) WORKTREE="$2"; shift 2 ;;
    --donor) DONOR="$2"; shift 2 ;;
    --plan) PLAN_BASELINE="$2"; shift 2 ;;
    --log-dir) LOG_DIR="$2"; shift 2 ;;
    -j|--jobs) JOBS="$2"; shift 2 ;;
    *) echo "Opção desconhecida: $1" >&2; usage >&2; exit 2 ;;
  esac
done

phase3_init
echo "== Fase III bootstrap (sem rede) =="
fail=0
for cmd in python3 make git sha256sum; do
  command -v "$cmd" >/dev/null || { echo "ERRO: comando ausente: $cmd" >&2; fail=1; }
done
phase3_check_toolchain || fail=1
phase3_check_donor "$DONOR" || fail=1
phase3_check_plan "$PLAN_BASELINE" || fail=1
phase3_require_file "Makefile.native" "$WORKTREE/Makefile.native" || fail=1
phase3_require_file "Makefile" "$WORKTREE/Makefile" || fail=1
phase3_require_file "native_romfree_build.py" "$WORKTREE/tools/native_romfree_build.py" || fail=1
if [[ ! -f "$WORKTREE/contracts/romfree-recipe.json" && ! -f "$WORKTREE/contracts/romfree-recipe.json.gz" ]]; then
  echo "ERRO: contratos ROM-free ausentes em $WORKTREE/contracts" >&2; fail=1
fi
if [[ "$fail" -ne 0 ]]; then
  echo "Bootstrap FALHOU; nenhuma alteração feita." >&2
  exit 1
fi
mkdir -p "$LOG_DIR"
ENV_FILE="$LOG_DIR/phase3-env.sh"
cat > "$ENV_FILE" <<EOF
# Gerado por tools/phase3/bootstrap.sh em $(date -Iseconds)
export P3_ROOT="$P3_ROOT"
export WORKTREE="$WORKTREE"
export SDK_ROOT="$SDK_ROOT"
export TOOLCHAIN="$TOOLCHAIN"
export CC="$CC"
export OBJCOPY="$OBJCOPY"
export READELF="$READELF"
export STRIP="$STRIP"
export SDL_CFLAGS="$SDL_CFLAGS"
export SDL_LIBS="$SDL_LIBS"
export TARGET_PAGE_SIZE="$TARGET_PAGE_SIZE"
export DONOR="$DONOR"
export PLAN_BASELINE="$PLAN_BASELINE"
export LOG_DIR="$LOG_DIR"
export JOBS="$JOBS"
EOF
GCC_VER="$("$CC" --version | head -1)"
DONOR_HEAD="$(git -C "$DONOR" rev-parse HEAD)"
WT_HEAD="$(git -C "$WORKTREE" rev-parse HEAD)"
PLAN_STAMP="$(cat "$PLAN_BASELINE/romfree-inputs.stamp" 2>/dev/null || echo '{}')"
PLAN_HASH="$(phase3_sha256 "$PLAN_BASELINE/plan.json")"
JSON="$LOG_DIR/donor-plan-check.json"
cat > "$JSON" <<EOF
{
  "ok": true,
  "generated_at": "$(date -Iseconds)",
  "p3_root": "$P3_ROOT",
  "worktree": "$WORKTREE",
  "worktree_head": "$WT_HEAD",
  "donor": "$DONOR",
  "donor_head": "$DONOR_HEAD",
  "donor_pin": "$DONOR_PIN",
  "cc": "$CC",
  "gcc_version": "$(echo "$GCC_VER" | sed 's/"/\\"/g')",
  "sdk_sdl_include": "$SDK_ROOT/SDL2/include",
  "sdk_rootfs_lib": "$SDK_ROOT/rootfs/usr/lib",
  "sdl_cflags": "$SDL_CFLAGS",
  "sdl_libs": "$SDL_LIBS",
  "plan_baseline": "$PLAN_BASELINE",
  "plan_json_sha256": "$PLAN_HASH",
  "plan_stamp": $PLAN_STAMP,
  "jobs": $JOBS,
  "page_size": $TARGET_PAGE_SIZE
}
EOF
echo "PASS: toolchain/sysroot/SDL/donor/plan válidos"
echo "  P3_ROOT=$P3_ROOT"
echo "  WORKTREE=$WORKTREE ($WT_HEAD)"
echo "  DONOR=$DONOR ($DONOR_HEAD)"
echo "  PLAN=$PLAN_BASELINE (plan.json sha256=$PLAN_HASH)"
echo "  env: $ENV_FILE"
echo "  check: $JSON"
