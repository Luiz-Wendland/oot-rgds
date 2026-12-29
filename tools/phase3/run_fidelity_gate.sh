#!/usr/bin/env bash
# Gate offline de fidelidade da Fase III: make test, parity de shader, probes
# p1_*/p110_*, donor renderer (se donor), auditorias offline e tests/phase3_*.
# Donor/ROM/fetch não são obrigatórios; dependências ausentes viram SKIP explícito.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=/dev/null
source "$SCRIPT_DIR/common.sh"

usage() { cat <<'EOF'
Uso: tools/phase3/run_fidelity_gate.sh [opções]
  --worktree DIR        worktree testado (default: este script)
  --donor DIR           donor pinado para probes p1_*/donor renderer (default: $P3_ROOT/repo/donor)
  --log-dir DIR         logs (default: $P3_ROOT/logs)
  --skip-make-test      não roda make test
  --no-coverage         não roda tools/check_phase3_coverage.py
  --fetch-baseline      tenta git fetch do commit 0330e... se objeto ausente (default: não; offline)
  --skip-donor-tests    força SKIP nos testes que exigem donor
  --strict              trata SKIP como falha (exit 1)
  --log FILE            caminho do log (default: $LOG_DIR/fidelity-gate-<ts>.log)
  --help                esta ajuda
Códigos: 0 PASS (com eventuais SKIP), 1 FAIL, 2 erro de uso.
EOF
}
SKIP_MAKE=0
NO_COVERAGE=0
FETCH_BASELINE=0
SKIP_DONOR=0
STRICT=0
LOG_FILE=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    --help|-h) usage; exit 0 ;;
    --worktree) WORKTREE="$2"; shift 2 ;;
    --donor) DONOR="$2"; shift 2 ;;
    --log-dir) LOG_DIR="$2"; shift 2 ;;
    --skip-make-test) SKIP_MAKE=1; shift ;;
    --no-coverage) NO_COVERAGE=1; shift ;;
    --fetch-baseline) FETCH_BASELINE=1; shift ;;
    --skip-donor-tests) SKIP_DONOR=1; shift ;;
    --strict) STRICT=1; shift ;;
    --log) LOG_FILE="$2"; shift 2 ;;
    *) echo "Opção desconhecida: $1" >&2; usage >&2; exit 2 ;;
  esac
done
phase3_init
mkdir -p "$LOG_DIR"
LOG_FILE="${LOG_FILE:-$LOG_DIR/fidelity-gate-$RUN_ID.log}"
: > "$LOG_FILE"
declare -a STEP_NAMES=() STEP_STATUS=() STEP_DETAIL=()
pass_n=0; fail_n=0; skip_n=0

log_line() { echo "$*" | tee -a "$LOG_FILE" >&2; }
record() {
  STEP_NAMES+=("$1"); STEP_STATUS+=("$2"); STEP_DETAIL+=("$3")
  log_line "[$2] $1 ${3:+— $3}"
}
run_cmd() {
  local name="$1"; shift
  if [[ "${DRY_FIDELITY:-0}" == "1" ]]; then record "$name" "SKIP" "dry-run"; return; fi
  log_line "== $name =="
  set +e
  ( "$@" ) >> "$LOG_FILE" 2>&1
  local rc=$?
  set -e
  if [[ "$rc" -eq 0 ]]; then
    pass_n=$((pass_n+1)); record "$name" "PASS" ""
  else
    fail_n=$((fail_n+1)); record "$name" "FAIL" "rc=$rc (ver log)"
  fi
}
skip_step() {
  local name="$1" why="$2"
  skip_n=$((skip_n+1)); record "$name" "SKIP" "$why"
}
BASE_TREE="$DONOR_BASE_TREE"
donor_reason=""
donor_usable() {
  donor_reason=""
  if [[ "$SKIP_DONOR" -ne 0 ]]; then donor_reason="--skip-donor-tests"; return 1; fi
  if [[ ! -e "$DONOR/.git" ]]; then donor_reason="donor ausente em $DONOR"; return 1; fi
  if [[ "$(git -C "$DONOR" rev-parse HEAD 2>/dev/null || true)" != "$DONOR_PIN" ]]; then
    donor_reason="donor HEAD difere do pin $DONOR_PIN"; return 1
  fi
  if ! git -C "$DONOR" diff --exit-code --quiet "$BASE_TREE" -- 2>/dev/null; then
    donor_reason="donor não está na BASE_TREE preparada (modificado por outra frente); valide/limpe o donor antes"
    return 1
  fi
  return 0
}

log_line "# Fase III fidelity gate — $(date -Iseconds)"
log_line "# worktree=$WORKTREE head=$(git -C "$WORKTREE" rev-parse HEAD 2>/dev/null || echo unknown) donor=$DONOR log=$LOG_FILE"
cd "$WORKTREE"

# 1. Coverage do tracker
if [[ "$NO_COVERAGE" -eq 0 && -f "$WORKTREE/tools/check_phase3_coverage.py" ]]; then
  run_cmd "coverage-tracker" "$PYTHON" "$WORKTREE/tools/check_phase3_coverage.py" --tracker "$WORKTREE/IMPLEMENTATION_TRACKER.md" --reports-dir "$WORKTREE/reports"
else
  skip_step "coverage-tracker" "checker ou tracker ausente"
fi

# 2. make test (baseline + novas fixtures)
if [[ "$SKIP_MAKE" -eq 1 ]]; then skip_step "make-test" "--skip-make-test"
else run_cmd "make-test" make -C "$WORKTREE" test; fi

# 3. shader source parity (objeto 0330e... deve existir no git local)
if [[ -f "$WORKTREE/tests/shader_source_parity.py" ]]; then
  BASE=0330e221fa0593c9c4409f3602e3d77121cb3ae8
  if git -C "$WORKTREE" cat-file -e "$BASE^{commit}" 2>/dev/null; then
    run_cmd "shader-source-parity" "$PYTHON" "$WORKTREE/tests/shader_source_parity.py"
  else
    if [[ "$FETCH_BASELINE" -eq 1 ]]; then
      log_line "== tentando fetch explícito de $BASE =="
      set +e
      git -C "$WORKTREE" fetch --no-tags --depth=1 origin "$BASE" >> "$LOG_FILE" 2>&1
      set -e
    fi
    if git -C "$WORKTREE" cat-file -e "$BASE^{commit}" 2>/dev/null; then
      run_cmd "shader-source-parity" "$PYTHON" "$WORKTREE/tests/shader_source_parity.py"
    else
      skip_step "shader-source-parity" "bloqueio offline: objeto $BASE ausente no clone local (use --fetch-baseline ou clone completo)"
    fi
  fi
else
  skip_step "shader-source-parity" "tests/shader_source_parity.py ausente"
fi

# 4. probes p1_* (requerem donor)
for probe in p1_depth_reference.py p1_fog_clip.py p1_combiner_key.py; do
  if [[ ! -f "$WORKTREE/tests/$probe" ]]; then
    skip_step "$probe" "script ausente"
  elif donor_usable; then
    run_cmd "$probe" "$PYTHON" "$WORKTREE/tests/$probe" "$DONOR"
  else
    donor_usable || true
    skip_step "$probe" "requer donor pinado 2e5f5864 + BASE_TREE limpa ($donor_reason)"
  fi
done

# 5. probes p110_* (offline)
for probe in p110_mote_alpha_probe.py p110_clip_depth_probe.py; do
  if [[ -f "$WORKTREE/tests/$probe" ]]; then
    run_cmd "$probe" "$PYTHON" "$WORKTREE/tests/$probe"
  else
    skip_step "$probe" "script ausente"
  fi
done
if [[ -f "$WORKTREE/tools/p110_visual_report.py" ]]; then
  run_cmd "p110_visual_report --self-test" "$PYTHON" "$WORKTREE/tools/p110_visual_report.py" --self-test
else
  skip_step "p110_visual_report --self-test" "script ausente"
fi

# 6. donor renderer (requer donor p0 + pkg-config sdl2 no host)
if [[ ! -f "$WORKTREE/tools/test-donor-renderer.sh" ]]; then
  skip_step "test-donor-renderer.sh" "script ausente"
elif ! donor_usable; then
  donor_usable || true
  skip_step "test-donor-renderer.sh" "requer donor pinado 2e5f5864 + BASE_TREE limpa ($donor_reason)"
elif ! command -v pkg-config >/dev/null || ! pkg-config --exists sdl2 2>/dev/null; then
  skip_step "test-donor-renderer.sh" "requer host SDL2/pk-config sdl2 para compilar o fixture donor"
else
  run_cmd "test-donor-renderer.sh" bash "$WORKTREE/tools/test-donor-renderer.sh" "$DONOR"
fi

# 7. auditorias offline (arquitetura/contratos/overlay/pacote/workspace)
declare -a AUDITS=(
  "tests/native_architecture_fixture.py"
  "tests/native_workspace_delta_fixture.py"
  "tests/native_build_contract_fixture.py"
  "tests/native_external_auth_fixture.py"
  "tests/romfree-auth.py"
  "tests/romfree-package.py"
  "tests/p0-package-boundary.py"
  "tests/p0-candidate.py"
  "tests/p1-validation-gate.py"
  "tests/tool_fixtures.py"
  "tests/phase1_prep_fixtures.py"
)
for a in "${AUDITS[@]}"; do
  if [[ -f "$WORKTREE/$a" ]]; then
    case "$a" in
      tests/romfree-package.py)
        run_cmd "$(basename "$a")" env AARCH64_CC="$CC" "$PYTHON" "$WORKTREE/$a" ;;
      *) run_cmd "$(basename "$a")" "$PYTHON" "$WORKTREE/$a" ;;
    esac
  else
    skip_step "$(basename "$a")" "script ausente"
  fi
done
if [[ -f "$WORKTREE/tools/native_architecture_gate.py" ]]; then
  run_cmd "native_architecture_gate" "$PYTHON" "$WORKTREE/tools/native_architecture_gate.py" --output "$LOG_DIR/architecture-dependencies-$RUN_ID.json"
else
  skip_step "native_architecture_gate" "script ausente"
fi
if [[ -f "$WORKTREE/tests/native-overlay-gate.py" ]]; then
  run_cmd "native-overlay-gate.py" "$PYTHON" "$WORKTREE/tests/native-overlay-gate.py"
else
  skip_step "native-overlay-gate.py" "script ausente"
fi
if [[ -f "$WORKTREE/tests/native_save_ownership.py" ]]; then
  if donor_usable; then
    run_cmd "native_save_ownership.py" "$PYTHON" "$WORKTREE/tests/native_save_ownership.py" "$DONOR"
  else
    run_cmd "native_save_ownership.py" "$PYTHON" "$WORKTREE/tests/native_save_ownership.py"
  fi
fi

# 8. quaisquer tests/phase3_* .py/.sh presentes neste worktree
shopt -s nullglob
for t in "$WORKTREE"/tests/phase3_*.py "$WORKTREE"/tests/phase3_*.sh; do
  base="$(basename "$t")"
  case "$base" in
    phase3_tooling_fixture.py) : ;; # já coberto na fixture; roda abaixo explicitamente uma vez
  esac
done
# loop único, sem duplicar
declare -A seen_phase3=()
for t in "$WORKTREE"/tests/phase3_*.py "$WORKTREE"/tests/phase3_*.sh; do
  base="$(basename "$t")"
  [[ -n "${seen_phase3[$base]:-}" ]] && continue
  seen_phase3[$base]=1
  if [[ "$base" == *.py ]]; then
    run_cmd "$base" "$PYTHON" "$t"
  else
    run_cmd "$base" bash "$t"
  fi
done
shopt -u nullglob

# 8b. wrappers das equipes (shaders/diag/KMS) e fixtures p3_* (perfis, diag tools).
for wrapper in "test_shaders.py|$PYTHON" "test_diag.sh|bash" "kms_check.sh|bash"; do
  file="${wrapper%%|*}"; interp="${wrapper##*|}"
  if [[ -f "$WORKTREE/tools/phase3/$file" ]]; then
    if [[ "$interp" == "$PYTHON" ]]; then
      run_cmd "tools/phase3/$file" "$PYTHON" "$WORKTREE/tools/phase3/$file"
    else
      run_cmd "tools/phase3/$file" bash "$WORKTREE/tools/phase3/$file"
    fi
  else
    skip_step "tools/phase3/$file" "script ausente"
  fi
done
shopt -s nullglob
for t in "$WORKTREE"/tests/p3_*.py "$WORKTREE"/tests/p3_*.sh; do
  base="$(basename "$t")"
  # The packager fixture seals the non-public reference runtime (a built game
  # ELF with private assets) and checks its pinned digest. A public checkout
  # cannot supply it, so skip with an explicit reason instead of failing.
  if [[ "$base" == p3_profiles_package_fixture.py && \
        ( ! -f "$P3_ROOT/reference/baseline-player/runtime.fixed" || \
          ! -f "$P3_ROOT/reference/baseline-player/link-report.json" ) ]]; then
    skip_step "$base" "requer reference/baseline-player (runtime privado, não público)"
    continue
  fi
  if [[ "$base" == *.py ]]; then
    run_cmd "$base" "$PYTHON" "$t"
  else
    run_cmd "$base" bash "$t"
  fi
done
shopt -u nullglob

# Resumo
SUM_JSON="$LOG_DIR/fidelity-gate-$RUN_ID.json"
{
  echo "{"
  echo "  \"generated_at\": \"$(date -Iseconds)\","
  echo "  \"worktree\": \"$WORKTREE\","
  echo "  \"donor\": \"$DONOR\","
  echo "  \"pass\": $pass_n, \"fail\": $fail_n, \"skip\": $skip_n,"
  echo "  \"steps\": ["
  total=${#STEP_NAMES[@]}
  for ((i=0; i<total; i++)); do
    sep=","; [[ $i -eq $((total-1)) ]] && sep=""
    detail="${STEP_DETAIL[$i]//\"/\\\"}"
    printf '    {"name": "%s", "status": "%s", "detail": "%s"}%s\n' "${STEP_NAMES[$i]}" "${STEP_STATUS[$i]}" "$detail" "$sep"
  done
  echo "  ]"
  echo "}"
} > "$SUM_JSON"
log_line "# RESUMO: PASS=$pass_n FAIL=$fail_n SKIP=$skip_n log=$LOG_FILE summary=$SUM_JSON"
if [[ "$fail_n" -gt 0 ]]; then exit 1; fi
if [[ "$STRICT" -eq 1 && "$skip_n" -gt 0 ]]; then exit 1; fi
exit 0
