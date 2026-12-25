#!/usr/bin/env bash
# Verifica independentemente SHA-256, relatório, ZIP, ELF embutido, launcher,
# flags de segurança e (quando source_commit == HEAD) o archive gate p19.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=/dev/null
source "$SCRIPT_DIR/common.sh"

usage() { cat <<'EOF'
Uso: tools/phase3/verify-package.sh [opções]
  --zip FILE             ZIP a verificar (default: $P3_ROOT/dist/oot-rgds-plus-phase3-reference.zip)
  --report FILE          relatório do pacote (default: $P3_ROOT/reference/baseline-package-report.json)
  --link-report FILE     link-report.json (default: $P3_ROOT/reference/baseline-player/link-report.json)
  --runtime FILE         runtime.fixed (default: $P3_ROOT/reference/baseline-player/runtime.fixed)
  --expected-sha256 HEX  SHA-256 esperado do ZIP (opcional; também compara com report)
  --worktree DIR         worktree para archive gate (default: este script)
  --no-archive-gate      não chama tests/p19_archive_gate.py
  --require-archive-gate falha se o archive gate p19 não puder ser executado (ex.: HEAD diferente)
  --help                 esta ajuda
Somente leitura; não altera o ZIP/report/link.
EOF
}
ZIP=""
REPORT=""
LINK=""
RUNTIME=""
EXPECTED=""
NO_ARCHIVE=0
REQUIRE_ARCHIVE=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --help|-h) usage; exit 0 ;;
    --zip) ZIP="$2"; shift 2 ;;
    --report) REPORT="$2"; shift 2 ;;
    --link-report) LINK="$2"; shift 2 ;;
    --runtime) RUNTIME="$2"; shift 2 ;;
    --expected-sha256) EXPECTED="$2"; shift 2 ;;
    --worktree) WORKTREE="$2"; shift 2 ;;
    --no-archive-gate) NO_ARCHIVE=1; shift ;;
    --require-archive-gate) REQUIRE_ARCHIVE=1; shift ;;
    *) echo "Opção desconhecida: $1" >&2; usage >&2; exit 2 ;;
  esac
done
phase3_init
ZIP="${ZIP:-$P3_ROOT/dist/oot-rgds-plus-phase3-reference.zip}"
REPORT="${REPORT:-$P3_ROOT/reference/baseline-package-report.json}"
LINK="${LINK:-$P3_ROOT/reference/baseline-player/link-report.json}"
RUNTIME="${RUNTIME:-$P3_ROOT/reference/baseline-player/runtime.fixed}"
phase3_require_file "zip" "$ZIP"
phase3_require_file "report" "$REPORT"
phase3_require_file "link-report" "$LINK"
phase3_require_file "runtime" "$RUNTIME"
if [[ -z "$EXPECTED" ]]; then EXPECTED="$(phase3_sha256 "$ZIP")"; fi
export VZ_ZIP="$ZIP" VZ_REPORT="$REPORT" VZ_LINK="$LINK" VZ_RUNTIME="$RUNTIME" VZ_EXPECTED="$EXPECTED"
export VZ_VERIFY="$SCRIPT_DIR/verify_phase3_zip.py"
"$PYTHON" - <<'PY'
import hashlib, json, os, subprocess, sys, tempfile, zipfile
from pathlib import Path
zip_p = Path(os.environ["VZ_ZIP"]); rep_p = Path(os.environ["VZ_REPORT"])
link_p = Path(os.environ["VZ_LINK"]); rt_p = Path(os.environ["VZ_RUNTIME"])
expected = os.environ["VZ_EXPECTED"].lower()
rep = json.loads(rep_p.read_text()); link = json.loads(link_p.read_text())
sha = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
actual = sha(zip_p)
if actual != expected:
    raise SystemExit(f"FALHA: sha256 do ZIP {actual} != esperado {expected}")
if rep.get("zip_sha256") != actual:
    raise SystemExit(f"FALHA: report.zip_sha256 {rep.get('zip_sha256')} != ZIP {actual}")
if sha(rt_p) != link.get("runtime_sha256"):
    raise SystemExit(f"FALHA: runtime sha256 {sha(rt_p)} != link-report.runtime_sha256 {link.get('runtime_sha256')}")
if rep.get("source_commit") != link.get("source_commit"):
    raise SystemExit("FALHA: source_commit difere entre report e link-report")
for k in ("physical_test", "public_release_approved", "runtime_reconstruction_verified"):
    if rep.get(k) is not False:
        raise SystemExit(f"FALHA: report.{k} deve ser false (obtido {rep.get(k)!r}); release/física não aprovados")

if rep.get("status") == "phase3_experimental_zip_built":
    audit = rep.get("audit", {})
    runtime = audit.get("runtime", {})
    if rep.get("elf_sha256") != runtime.get("elf_sha256"):
        raise SystemExit("FALHA: report.elf_sha256 difere de audit.runtime.elf_sha256")
    if rep.get("recipe_sha256") != runtime.get("recipe_sha256"):
        raise SystemExit("FALHA: report.recipe_sha256 difere de audit.runtime.recipe_sha256")
    if rep.get("link_report_sha256") != sha(link_p):
        raise SystemExit("FALHA: link_report_sha256 difere do link-report informado")
    if runtime.get("asset_sections") != 1006 or runtime.get("overlay_spans") != 173:
        raise SystemExit(f"FALHA: audit de overlay/asset sections inesperado: {runtime}")
    if runtime.get("page_size") != 4096 or runtime.get("recipe_format") != 2 or runtime.get("recipe_ranges") != 1179:
        raise SystemExit(f"FALHA: audit de page_size/recipe inesperado: {runtime}")
    proc = subprocess.run([sys.executable, os.environ["VZ_VERIFY"], str(zip_p)],
                          text=True, capture_output=True)
    if proc.returncode != 0:
        raise SystemExit("FALHA: verify_phase3_zip.py: " + (proc.stdout + proc.stderr).strip())
    print(f"PASS: ZIP/ELF/runtime/report Fase 3 auditados: zip={actual} elf={rep.get('elf_sha256')} runtime={link.get('runtime_sha256')} source_commit={rep.get('source_commit')}")
    raise SystemExit(0)

if rep.get("status") != "source_only_zip_review_candidate":
    raise SystemExit(f"FALHA: status inesperado no report: {rep.get('status')}")
audit = rep.get("audit", {})
if not audit.get("overlay_provenance") or audit.get("asset_sections") != 1006 or audit.get("overlay_spans") != 173:
    raise SystemExit(f"FALHA: audit de overlay/asset sections inesperado: {audit}")
if audit.get("page_size") != 4096 or audit.get("recipe_format") != 2 or audit.get("recipe_ranges") != 1179:
    raise SystemExit(f"FALHA: audit de page_size/recipe inesperado: {audit}")
with zipfile.ZipFile(zip_p) as z:
    bad = z.testzip()
    if bad is not None:
        raise SystemExit(f"FALHA: CRC inválido em {bad}")
    names = z.namelist()
    if len(names) != len(set(names)):
        raise SystemExit("FALHA: nomes duplicados no ZIP")
    for x in z.infolist():
        if x.filename.endswith(("/baserom.z64", "/external-data.bin", "/oot-native.sram", ".sav")):
            raise SystemExit(f"FALHA: membro proibido no ZIP: {x.filename}")
    forbidden = ("baserom", "/external-data.bin", "/oot-native.sram")
    if any(any(f in n for f in forbidden) for n in names):
        raise SystemExit("FALHA: membro proibido no ZIP (baserom/external-data/sram)")
    elf_name = "oot-rgds-plus/game.elf"
    if elf_name not in names:
        raise SystemExit(f"FALHA: {elf_name} ausente no ZIP")
    elf = z.read(elf_name)
    if hashlib.sha256(elf).hexdigest() != audit.get("elf_sha256"):
        raise SystemExit("FALHA: elf_sha256 do game.elf difere do audit do report")
    for req in ("Ocarina of Time.sh", elf_name):
        if req not in names:
            raise SystemExit(f"FALHA: membro obrigatório ausente: {req}")
        if (z.getinfo(req).external_attr >> 16) & 0o111 != 0o111:
            raise SystemExit(f"FALHA: {req} sem bit executável")
    with tempfile.TemporaryDirectory(prefix="phase3-verify-") as d:
        z.extractall(d)
        subprocess.run(["bash", "-n", str(Path(d) / "Ocarina of Time.sh")], check=True)
print(f"PASS: ZIP/ELF/runtime/report auditados: zip={actual} elf={audit.get('elf_sha256')} runtime={link.get('runtime_sha256')} source_commit={rep.get('source_commit')}")
PY
REPORT_STATUS="$("$PYTHON" -c 'import json,sys; print(json.load(open(sys.argv[1])).get("status",""))' "$REPORT")"
if [[ "$REPORT_STATUS" == "phase3_experimental_zip_built" ]]; then
  echo "PASS: verify-package OK ($ZIP) [Phase 3 phase3_experimental_zip_built; p19 legado não se aplica]"
  exit 0
fi
if [[ "$NO_ARCHIVE" -eq 0 && -f "$WORKTREE/tests/p19_archive_gate.py" ]]; then
  REPORT_COMMIT="$("$PYTHON" -c 'import json,sys; print(json.load(open(sys.argv[1]))["source_commit"])' "$REPORT")"
  HEAD_COMMIT="$(git -C "$WORKTREE" rev-parse HEAD 2>/dev/null || echo none)"
  if [[ "$REPORT_COMMIT" == "$HEAD_COMMIT" ]]; then
    "$PYTHON" "$WORKTREE/tests/p19_archive_gate.py" "$ZIP" "$REPORT" "$LINK"
  elif [[ "$REQUIRE_ARCHIVE" -eq 1 ]]; then
    echo "ERRO: archive gate p19 exige HEAD=$REPORT_COMMIT, worktree está em $HEAD_COMMIT" >&2
    exit 1
  else
    echo "AVISO: archive gate p19 não executado: source_commit do pacote=$REPORT_COMMIT difere do HEAD=$HEAD_COMMIT (execute num checkout da fonte ou use --no-archive-gate)." >&2
  fi
elif [[ "$REQUIRE_ARCHIVE" -eq 1 ]]; then
  echo "ERRO: tests/p19_archive_gate.py ausente ou --no-archive-gate" >&2; exit 1
fi
echo "PASS: verify-package OK ($ZIP)"
