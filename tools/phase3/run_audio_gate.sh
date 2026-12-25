#!/usr/bin/env bash
# Gate de áudio da Fase III: make test-audio (fixtures baseline + tests/phase3_*audio*)
# e, se presentes, scripts de hash PCM/campanha offline. Sem donor/rede.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=/dev/null
source "$SCRIPT_DIR/common.sh"

usage() { cat <<'EOF'
Uso: tools/phase3/run_audio_gate.sh [opções]
  --worktree DIR   worktree testado (default: este script)
  --log-dir DIR    logs (default: $P3_ROOT/logs)
  --log FILE       log (default: $LOG_DIR/audio-gate-<ts>.log)
  --strict         falha se houver SKIP
  --help           esta ajuda
Sem rede. Requer toolchain host/SDL para fixtures de áudio; sem donor/ROM.
EOF
}
STRICT=0
LOG_FILE=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    --help|-h) usage; exit 0 ;;
    --worktree) WORKTREE="$2"; shift 2 ;;
    --log-dir) LOG_DIR="$2"; shift 2 ;;
    --log) LOG_FILE="$2"; shift 2 ;;
    --strict) STRICT=1; shift ;;
    *) echo "Opção desconhecida: $1" >&2; usage >&2; exit 2 ;;
  esac
done
phase3_init
mkdir -p "$LOG_DIR"
LOG_FILE="${LOG_FILE:-$LOG_DIR/audio-gate-$RUN_ID.log}"
: > "$LOG_FILE"
pass_n=0; fail_n=0; skip_n=0
run_cmd() {
  local name="$1"; shift
  echo "== $name ==" >> "$LOG_FILE"
  set +e
  ( "$@" ) >> "$LOG_FILE" 2>&1
  local rc=$?
  set -e
  if [[ "$rc" -eq 0 ]]; then pass_n=$((pass_n+1)); echo "[PASS] $name" | tee -a "$LOG_FILE" >&2
  else fail_n=$((fail_n+1)); echo "[FAIL] $name rc=$rc (ver $LOG_FILE)" | tee -a "$LOG_FILE" >&2; fi
}
echo "# Fase III audio gate — $(date -Iseconds)" >> "$LOG_FILE"
echo "# worktree=$WORKTREE head=$(git -C "$WORKTREE" rev-parse HEAD 2>/dev/null || echo unknown)" >> "$LOG_FILE"
cd "$WORKTREE"
run_cmd "make-test-audio" make -C "$WORKTREE" test-audio
# Scripts explícitos de áudio/PCM da Fase III (se existirem)
shopt -s nullglob
declare -A seen=()
for t in "$WORKTREE"/tests/phase3_*audio*.py "$WORKTREE"/tests/phase3_*audio*.sh \
         "$WORKTREE"/tests/phase3_*pcm*.py "$WORKTREE"/tests/phase3_*pcm*.sh; do
  base="$(basename "$t")"
  [[ -n "${seen[$base]:-}" ]] && continue
  seen[$base]=1
  case "$base" in
    *.py) run_cmd "$base" "$PYTHON" "$t" ;;
    *.sh) run_cmd "$base" bash "$t" ;;
  esac
done
shopt -u nullglob
if [[ -f "$WORKTREE/tests/phase3_tooling_fixture.py" ]]; then
  # não duplica; tooling fixture é executada no gate de fidelidade
  :
fi
echo "# RESUMO AUDIO: PASS=$pass_n FAIL=$fail_n SKIP=$skip_n log=$LOG_FILE" | tee -a "$LOG_FILE" >&2
[[ "$fail_n" -eq 0 ]] || exit 1
[[ "$STRICT" -eq 1 && "$skip_n" -gt 0 ]] && exit 1
exit 0
