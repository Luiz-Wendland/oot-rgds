#!/usr/bin/env bash
# Empacota um player ROM-free usando pack_phase3.py (se existir) ou o
# empacotador existente tools/native_romfree_package.py. Sem rede.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=/dev/null
source "$SCRIPT_DIR/common.sh"

usage() { cat <<'EOF'
Uso: tools/phase3/package.sh [opções]
  --worktree DIR      worktree/repo com tools (default: este script)
  --player-dir DIR    diretório com runtime.fixed + link-report.json
                      (default: $DONOR/build/rgds-romfree/player)
  --runtime FILE      runtime.fixed (alternativa a --player-dir)
  --link-report FILE  link-report.json (alternativa a --player-dir)
  --output FILE       ZIP de saída (default: $P3_ROOT/dist/oot-rgds-plus-phase3-<ts>.zip)
  --report FILE       relatório JSON (default: <output sem .zip>-package-report.json)
  --strip PATH        binário strip (default: toolchain strip)
  --packer FILE       força empacotador (default: pack_phase3.py se existir, senão
                      tools/native_romfree_package.py)
  --log-dir DIR       logs (default: $P3_ROOT/logs)
  --no-verify         não chama verify-package.sh ao final
  --dry-run           imprime comando sem executar
  --help              esta ajuda
Interface esperada do pack_phase3.py (ou native_romfree_package.py):
  python3 <packer> --runtime FILE --link-report FILE --strip PATH --output ZIP --report JSON
EOF
}
PLAYER_DIR=""
RUNTIME=""
LINK_REPORT=""
OUTPUT=""
REPORT=""
PACKER=""
DRY_RUN=0
DO_VERIFY=1
while [[ $# -gt 0 ]]; do
  case "$1" in
    --help|-h) usage; exit 0 ;;
    --worktree) WORKTREE="$2"; shift 2 ;;
    --player-dir) PLAYER_DIR="$2"; shift 2 ;;
    --runtime) RUNTIME="$2"; shift 2 ;;
    --link-report) LINK_REPORT="$2"; shift 2 ;;
    --output) OUTPUT="$2"; shift 2 ;;
    --report) REPORT="$2"; shift 2 ;;
    --strip) STRIP="$2"; shift 2 ;;
    --packer) PACKER="$2"; shift 2 ;;
    --log-dir) LOG_DIR="$2"; shift 2 ;;
    --no-verify) DO_VERIFY=0; shift ;;
    --dry-run) DRY_RUN=1; shift ;;
    *) echo "Opção desconhecida: $1" >&2; usage >&2; exit 2 ;;
  esac
done
phase3_init
phase3_check_toolchain
PLAYER_DIR="${PLAYER_DIR:-$DONOR/build/rgds-romfree/player}"
if [[ -z "$RUNTIME" && -f "$PLAYER_DIR/runtime.fixed" ]]; then RUNTIME="$PLAYER_DIR/runtime.fixed"; fi
if [[ -z "$LINK_REPORT" && -f "$PLAYER_DIR/link-report.json" ]]; then LINK_REPORT="$PLAYER_DIR/link-report.json"; fi
if [[ -z "$RUNTIME" || -z "$LINK_REPORT" ]]; then
  echo "ERRO: informe --runtime/--link-report ou --player-dir com runtime.fixed e link-report.json" >&2
  exit 2
fi
phase3_require_file "runtime" "$RUNTIME"
phase3_require_file "link-report" "$LINK_REPORT"
phase3_require_file "strip" "$STRIP"
OUTPUT="${OUTPUT:-$P3_ROOT/dist/oot-rgds-plus-phase3-$RUN_ID.zip}"
REPORT="${REPORT:-${OUTPUT%.zip}-package-report.json}"
if [[ -z "$PACKER" ]]; then
  if [[ -n "${PACK_PHASE3:-}" ]]; then PACKER="$PACK_PHASE3"
  elif [[ -f "$WORKTREE/tools/pack_phase3.py" ]]; then PACKER="$WORKTREE/tools/pack_phase3.py"
  elif [[ -f "$WORKTREE/tools/phase3/pack_phase3.py" ]]; then PACKER="$WORKTREE/tools/phase3/pack_phase3.py"
  elif [[ -f "$WORKTREE/pack_phase3.py" ]]; then PACKER="$WORKTREE/pack_phase3.py"
  else PACKER="$WORKTREE/tools/native_romfree_package.py"; fi
fi
phase3_require_file "packer" "$PACKER"
PACK_CMD=("$PYTHON" "$PACKER" --runtime "$RUNTIME" --link-report "$LINK_REPORT"
  --strip "$STRIP" --output "$OUTPUT" --report "$REPORT")
if [[ "$DRY_RUN" -eq 1 ]]; then
  echo "[dry-run] packer=$PACKER"
  printf '[dry-run] comando:'; printf ' %q' "${PACK_CMD[@]}"; printf '\n'
  echo "[dry-run] output=$OUTPUT report=$REPORT"
  exit 0
fi
mkdir -p "$LOG_DIR" "$(dirname "$OUTPUT")" "$(dirname "$REPORT")"
LOG_FILE="$LOG_DIR/package-$RUN_ID.log"
{
  echo "# Fase III package — $(date -Iseconds)"
  echo "# worktree=$WORKTREE head=$(git -C "$WORKTREE" rev-parse HEAD 2>/dev/null || echo unknown)"
  echo "# packer=$PACKER"
  echo "# runtime=$RUNTIME link_report=$LINK_REPORT"
  echo "# output=$OUTPUT report=$REPORT"
} > "$LOG_FILE"
echo "== package: $PACKER =="
set +e
( cd "$WORKTREE" && "${PACK_CMD[@]}" ) >> "$LOG_FILE" 2>&1
rc=$?
set -e
if [[ "$rc" -ne 0 ]]; then
  echo "ERRO: empacotamento falhou (rc=$rc); ver $LOG_FILE" >&2
  tail -25 "$LOG_FILE" >&2 || true
  exit "$rc"
fi
phase3_require_file "zip" "$OUTPUT"
phase3_require_file "report" "$REPORT"
ZIP_SHA="$(phase3_sha256 "$OUTPUT")"
echo "PASS: pacote gerado"
echo "  log: $LOG_FILE"
echo "  zip: $OUTPUT ($ZIP_SHA, $(stat -c%s "$OUTPUT") bytes)"
echo "  report: $REPORT"
if [[ "$DO_VERIFY" -eq 1 ]]; then
  VERIFY_ARGS=(--zip "$OUTPUT" --report "$REPORT" --link-report "$LINK_REPORT" --runtime "$RUNTIME" --expected-sha256 "$ZIP_SHA" --worktree "$WORKTREE")
  bash "$SCRIPT_DIR/verify-package.sh" "${VERIFY_ARGS[@]}"
fi
