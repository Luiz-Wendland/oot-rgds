#!/usr/bin/env python3
"""Fixture positiva/negativa do tracker/coverage e dos wrappers de tooling."""
from __future__ import annotations
import copy
import importlib.util
import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CHECKER = ROOT / "tools" / "check_phase3_coverage.py"
TRACKER = ROOT / "IMPLEMENTATION_TRACKER.md"

spec = importlib.util.spec_from_file_location("coverage", CHECKER)
coverage = importlib.util.module_from_spec(spec)
spec.loader.exec_module(coverage)


def valid_row(iid):
    uni = coverage.universe_of(iid)
    dep = "sem dependência bloqueante identificada (fixture)"
    return {
        "ID": iid, "Universo": uni, "Frente/descrição": "item sintético de fixture",
        "Prioridade": "P2", "Dependência": dep, "Equipe": "tooling",
        "Arquivos": "tests/phase3_tooling_fixture.py",
        "status": "PREEXISTING", "status_fase3": "PENDENTE",
        "Commit": "base:187bb92",
        "Teste/evidência": "tests/phase3_tooling_fixture.py (fixture sintética)",
        "Limitações": "limitação sintética da fixture para teste de consistência",
        "Risco fidelidade": "risco sintético de fidelidade",
        "Ativação": "prevista atrás de flag/opt-in (fixture)",
        "Justificativa/decisão": "justificativa sintética suficientemente longa para a fixture",
        "impl": "PARCIAL", "integração": "PENDENTE", "compilação": "N_A",
        "testes": "PARCIAL", "equivalência": "PARCIAL", "pacote": "N_A",
        "validação física": "N_A",
    }


def write_tracker(path, rows, header=None):
    header = header or coverage.HEADER
    lines = ["# Fixture tracker", "", "| " + " | ".join(header) + " |",
             "|" + "---|" * len(header)]
    for row in rows:
        lines.append("| " + " | ".join(str(row.get(k, "-")) for k in header) + " |")
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def check(tmp, rows, expect_ok, expect_rules=(), name="case"):
    tracker = tmp / f"{name}.md"
    write_tracker(tracker, rows)
    out = tmp / f"{name}-reports"
    proc = subprocess.run(
        [sys.executable, str(CHECKER), "--tracker", str(tracker),
         "--no-audit-sources", "--reports-dir", str(out)],
        text=True, capture_output=True)
    ok = proc.returncode == 0
    assert ok == expect_ok, f"{name}: rc={proc.returncode}\nstdout={proc.stdout}\nstderr={proc.stderr}"
    assert (out / "PHASE3_COVERAGE.md").is_file()
    assert (out / "phase3_coverage.json").is_file()
    assert (out / "phase3_coverage.csv").is_file()
    data = json.loads((out / "phase3_coverage.json").read_text(encoding="utf-8"))
    assert data["ok"] == expect_ok
    rules = {e["rule"] for e in data["errors"]}
    for rule in expect_rules:
        assert rule in rules, f"{name}: esperava regra {rule}, obtive {sorted(rules)}\n{data['errors'][:5]}"
    return data, rules


def test_positive_and_negative(tmp):
    ids = coverage.expected_ids()
    assert len(ids) == 325
    base = [valid_row(i) for i in ids]
    data, _ = check(tmp, base, True, name="positive")
    assert data["summary"]["rows_total"] == 325
    assert not data["summary"]["missing"] and not data["summary"]["unknown"]

    # 1. ID ausente
    rows = copy.deepcopy(base); rows.pop(0)
    _, rules = check(tmp, rows, False, ("ausente",), "missing")
    # 2. ID duplicado
    rows = copy.deepcopy(base); rows.append(copy.deepcopy(rows[1]))
    _, rules = check(tmp, rows, False, ("duplicado",), "duplicate")
    # 3. ID desconhecido
    rows = copy.deepcopy(base); rows[-1]["ID"] = "R2-999"
    _, rules = check(tmp, rows, False, ("desconhecido", "ausente"), "unknown")
    # 4. sem justificativa
    rows = copy.deepcopy(base); rows[0]["Justificativa/decisão"] = "-"
    _, rules = check(tmp, rows, False, ("campo_vazio", "pendencia_sem_justificativa"), "nojust")
    # 5. status inválido
    rows = copy.deepcopy(base); rows[0]["status"] = "PENDING"
    _, rules = check(tmp, rows, False, ("status_invalido",), "badstatus")
    # 6. IMPLEMENTED sem commit/evidência/teste
    rows = copy.deepcopy(base); r = rows[0]
    r.update({"status": "IMPLEMENTED", "status_fase3": "CONCLUIDO", "impl": "OK",
              "Commit": "-", "testes": "OK"})
    _, rules = check(tmp, rows, False, ("implementacao_sem_commit", "status_sem_commit"), "impl_nocommit")
    # 6b. IMPLEMENTED com testes=NAO
    rows = copy.deepcopy(base); r = rows[1]
    r.update({"status": "IMPLEMENTED", "status_fase3": "CONCLUIDO", "impl": "OK",
              "Commit": "base:187bb92", "testes": "NAO"})
    _, rules = check(tmp, rows, False, ("implementacao_sem_teste", "implementado_sem_teste", "concluido_sem_teste"), "impl_notest")
    # 7. experimento sem ativação
    rows = copy.deepcopy(base); r = rows[2]
    r.update({"status": "IMPLEMENTED_EXPERIMENTAL", "status_fase3": "CONCLUIDO",
              "impl": "EXPERIMENTAL", "testes": "OK", "equivalência": "PARCIAL",
              "Ativação": "não ativado"})
    _, rules = check(tmp, rows, False, ("experimento_sem_ativacao",), "exp_noflag")
    # 8. pendência sem justificativa
    rows = copy.deepcopy(base); rows[3]["Justificativa/decisão"] = "-"
    _, rules = check(tmp, rows, False, ("campo_vazio", "pendencia_sem_justificativa"), "pend_nojust")
    # 9. alteração/integração sem teste
    rows = copy.deepcopy(base); r = rows[4]
    r.update({"impl": "OK", "integração": "OK", "testes": "NAO", "compilação": "OK"})
    _, rules = check(tmp, rows, False, ("integracao_sem_teste", "compilacao_sem_teste", "implementacao_sem_teste"), "notest")
    # 10. NEEDS_HARDWARE sem validação física/limitação
    rows = copy.deepcopy(base); r = rows[5]
    r.update({"status": "NEEDS_HARDWARE", "status_fase3": "PENDENTE", "impl": "PENDENTE",
              "testes": "PENDENTE", "validação física": "N_A", "Limitações": "-"})
    _, rules = check(tmp, rows, False, ("hardware_sem_validacao", "hardware_sem_limitacao"), "hw_nophys")
    # 11. REJECTED com implementação
    rows = copy.deepcopy(base); r = rows[6]
    r.update({"status": "REJECTED", "status_fase3": "NAO_SE_APLICA", "impl": "OK",
              "testes": "OK", "Ativação": "default"})
    _, rules = check(tmp, rows, False, ("rejeitado_com_implementacao",), "rej_impl")
    # 12. BLOCKED_EXTERNAL sem dependência
    rows = copy.deepcopy(base); r = rows[7]
    r.update({"status": "BLOCKED_EXTERNAL", "status_fase3": "PENDENTE", "Dependência": "-"})
    _, rules = check(tmp, rows, False, ("bloqueado_sem_dependencia",), "blocked_nodep")
    # 13. universe errado
    rows = copy.deepcopy(base); rows[8]["Universo"] = "OP"
    _, rules = check(tmp, rows, False, ("universo",), "wronguniverse")
    # 14. PREEXISTING sem evidência/arquivos/commit
    rows = copy.deepcopy(base); r = rows[9]
    r.update({"Teste/evidência": "-", "Arquivos": "-", "Commit": "-"})
    _, rules = check(tmp, rows, False, ("preexisting_sem_evidencia", "preexisting_sem_arquivos", "preexisting_sem_commit"), "pre_noev")
    # 15. EXPERIMENTAL válido (positivo)
    rows = copy.deepcopy(base); r = rows[10]
    r.update({"status": "IMPLEMENTED_EXPERIMENTAL", "status_fase3": "CONCLUIDO",
              "impl": "EXPERIMENTAL", "testes": "OK", "equivalência": "PARCIAL",
              "Commit": "base:187bb92",
              "Ativação": "opt-in RGDS_P3_EXPERIMENTAL=1 (fixture)"})
    check(tmp, rows, True, name="exp_valid")
    # 16. NOT_APPLICABLE válido (positivo)
    rows = copy.deepcopy(base); r = rows[11]
    r.update({"status": "NOT_APPLICABLE", "status_fase3": "NAO_SE_APLICA",
              "impl": "N_A", "integração": "N_A", "compilação": "N_A",
              "testes": "N_A", "equivalência": "N_A", "Ativação": "não ativado"})
    check(tmp, rows, True, name="na_valid")


def test_real_tracker():
    proc = subprocess.run(
        [sys.executable, str(CHECKER), "--tracker", str(TRACKER),
         "--reports-dir", str(ROOT / "reports")],
        cwd=ROOT, text=True, capture_output=True)
    assert proc.returncode == 0, f"tracker real falhou:\n{proc.stdout}\n{proc.stderr}"
    assert "325/325" in proc.stdout


def test_scripts_help():
    scripts = ["bootstrap.sh", "build-reference.sh", "build-experimental.sh",
               "build-all.sh", "run_fidelity_gate.sh", "run_audio_gate.sh",
               "package.sh", "verify-package.sh"]
    for name in scripts:
        p = ROOT / "tools" / "phase3" / name
        assert p.is_file(), f"script ausente: {p}"
        syntax = subprocess.run(["bash", "-n", str(p)], text=True, capture_output=True)
        assert syntax.returncode == 0, f"bash -n falhou em {name}: {syntax.stderr}"
        help_run = subprocess.run(["bash", str(p), "--help"], text=True, capture_output=True,
                                  env={**__import__("os").environ, "P3_ROOT": str(ROOT.parent.parent)})
        assert help_run.returncode == 0, f"--help falhou em {name}: {help_run.stderr}"


def main():
    test_real_tracker()
    with tempfile.TemporaryDirectory(prefix="phase3-tooling-fixture-") as d:
        test_positive_and_negative(Path(d))
    test_scripts_help()
    print("PASS: phase3 tracker coverage fixture (positive/negative) + real tracker + script syntax/--help")


if __name__ == "__main__":
    main()
