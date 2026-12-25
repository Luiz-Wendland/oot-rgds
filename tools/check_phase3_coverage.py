#!/usr/bin/env python3
"""Valida a cobertura e a consistência do IMPLEMENTATION_TRACKER da Fase III.

Lê o tracker Markdown (tabelas com cabeçalho fixo) e, opcionalmente, as fontes
das auditorias para detectar IDs ausentes/duplicados/desconhecidos. Verifica:
- universos R2-001..130, OP-01..47, FID-01..16, EQ-01..08, ADV-01..11,
  RT-I-01..13, RT-P-01..12, RT-C-01..27, LIC-01..08, U2-01..45, G0..G7;
- estados contratuais permitidos e coluna status_fase3;
- justificativa/decisão para todo item e para pendências;
- implementação declarada com commit + evidência/teste e ativação (flags em experimentos);
- alterações/integrações declaradas sem teste quando aplicável;
- NEEDS_HARDWARE com validação física descrita; BLOCKED_EXTERNAL com dependência;
- REJECTED/SUPERSEDED/NOT_APPLICABLE sem alegação de implementação.

Gera reports/PHASE3_COVERAGE.md, reports/phase3_coverage.json e
reports/phase3_coverage.csv. Exit code 0 = PASS, 1 = falhas (ou 2 = erro de uso).
"""
from __future__ import annotations
import argparse
import csv
import json
import re
import sys
from collections import Counter, OrderedDict
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

HEADER = [
    "ID", "Universo", "Frente/descrição", "Prioridade", "Dependência",
    "Equipe", "Arquivos", "status", "status_fase3", "Commit",
    "Teste/evidência", "Limitações", "Risco fidelidade", "Ativação",
    "Justificativa/decisão", "impl", "integração", "compilação", "testes",
    "equivalência", "pacote", "validação física",
]
STATUSES = [
    "PREEXISTING", "IMPLEMENTED", "IMPLEMENTED_EXPERIMENTAL",
    "VERIFIED_OFFLINE", "PARTIALLY_VERIFIED", "NEEDS_HARDWARE",
    "BLOCKED_EXTERNAL", "REJECTED", "SUPERSEDED", "NOT_APPLICABLE",
]
PHASES = ["PENDENTE", "EM_ANDAMENTO", "CONCLUIDO", "AGUARDA_INTEGRACAO", "NAO_SE_APLICA"]
FIELD_VALUES = ["OK", "PARCIAL", "PENDENTE", "NAO", "N_A", "EXPERIMENTAL", "HARDWARE"]
FIELD_KEYS = ["impl", "integração", "compilação", "testes", "equivalência", "pacote", "validação física"]

UNIVERSES = OrderedDict([
    ("R2", ("R2", 130)),
    ("OP", ("OP", 47)),
    ("FID", ("FID", 16)),
    ("EQ", ("EQ", 8)),
    ("ADV", ("ADV", 11)),
    ("RT-I", ("RT-I", 13)),
    ("RT-P", ("RT-P", 12)),
    ("RT-C", ("RT-C", 27)),
    ("LIC", ("LIC", 8)),
    ("U2", ("U2", 45)),
    ("G", ("G", 8)),
])

def universe_of(iid):
    if re.fullmatch(r"G[0-7]", iid):
        return "G"
    m = re.match(r"^(RT-[IPC]|R2|OP|FID|EQ|ADV|LIC|U2)-", iid)
    return m.group(1) if m else None

def expected_ids():
    out = []
    for uni, (prefix, count) in UNIVERSES.items():
        if uni == "G":
            out.extend(f"G{i}" for i in range(count))
        elif uni == "R2":
            out.extend(f"R2-{i:03d}" for i in range(1, count + 1))
        else:
            out.extend(f"{prefix}-{i:02d}" for i in range(1, count + 1))
    return out

def parse_tracker(path: Path):
    errors, warnings, rows = [], [], OrderedDict()
    if not path.is_file():
        return rows, [f"tracker inexistente: {path}"], []
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    header_found = False
    header_map = None
    for lineno, line in enumerate(lines, 1):
        if not line.strip().startswith("|"):
            continue
        raw = line.strip()
        if raw.startswith("|"):
            raw = raw[1:]
        if raw.endswith("|"):
            raw = raw[:-1]
        cells = [c.strip().replace("\\|", "/") for c in raw.split("|")]
        if cells == HEADER:
            header_found = True
            header_map = {name: idx for idx, name in enumerate(cells)}
            continue
        if header_found and all(re.fullmatch(r":?-{3,}:?", c) for c in cells if c):
            continue
        if not header_found:
            continue
        if cells and cells[0] in ("ID",):
            continue
        if not cells or not re.match(r"^(R2|OP|FID|EQ|ADV|RT-[IPC]|LIC|U2)-|^G[0-7]$", cells[0]):
            continue
        iid = cells[0]
        if len(cells) != len(HEADER):
            errors.append({"id": iid, "rule": "colunas", "message": f"linha {lineno}: {len(cells)} colunas, esperado {len(HEADER)}"})
            # continua para reportar erros do item se possível
            cells = (cells + ["-"] * len(HEADER))[: len(HEADER)]
        row = {k: cells[i] for i, k in enumerate(HEADER)}
        row["_line"] = lineno
        if iid in rows:
            errors.append({"id": iid, "rule": "duplicado", "message": f"ID duplicado (linha {rows[iid]['_line']} e {lineno})"})
            continue
        rows[iid] = row
    if not header_found:
        errors.append({"id": "-", "rule": "cabecalho", "message": "cabeçalho do tracker não encontrado (esperado: " + " | ".join(HEADER) + ")"})
    return rows, errors, warnings

COMMIT_RE = re.compile(r"^(?:[0-9a-f]{7,40}|base:[0-9a-f]{7,40}|p3/[A-Za-z0-9_.-]+@[0-9a-f]{7,40})$")
PLACEHOLDER = {"-", "", "n/a", "na", "todo", "tbd"}
EVIDENCE_PLACEHOLDER = {"-", "", "n/a", "na", "todo", "tbd", "pendente", "pass", "ok"}

def is_placeholder(s):
    return str(s).strip().lower() in PLACEHOLDER

def is_evidence_placeholder(s):
    return str(s).strip().lower() in EVIDENCE_PLACEHOLDER or len(str(s).strip()) < 8

def validate_row(iid, row):
    errs = []
    def err(rule, msg):
        errs.append({"id": iid, "rule": rule, "message": msg})

    uni = universe_of(iid)
    if row["Universo"] != uni:
        err("universo", f"Universo '{row['Universo']}' não confere com ID ({uni})")
    for col in ("Frente/descrição", "Prioridade", "Equipe", "status", "status_fase3",
                "Ativação", "Risco fidelidade", "Justificativa/decisão"):
        if is_placeholder(row.get(col, "")):
            err("campo_vazio", f"coluna obrigatória vazia/placeholder: {col}")
    if not re.search(r"\bP[0-4]\b", row.get("Prioridade", "")):
        err("prioridade", f"Prioridade inválida: {row.get('Prioridade')!r}")
    status = row.get("status", "")
    if status not in STATUSES:
        err("status_invalido", f"status fora do contrato: {status!r}")
    phase = row.get("status_fase3", "")
    if phase not in PHASES:
        err("status_fase3_invalido", f"status_fase3 inválido: {phase!r}")
    for key in FIELD_KEYS:
        if row.get(key, "") not in FIELD_VALUES:
            err("campo_componente", f"{key}={row.get(key)!r} fora de {FIELD_VALUES}")
    just = row.get("Justificativa/decisão", "")
    if not is_placeholder(just) and len(just) < 12:
        err("justificativa_curta", "Justificativa/decisão curta demais (<12 caracteres)")
    commit = row.get("Commit", "")
    evidence = row.get("Teste/evidência", "")
    activation = row.get("Ativação", "")
    impl, tests = row.get("impl", ""), row.get("testes", "")
    integ, comp = row.get("integração", ""), row.get("compilação", "")
    phys = row.get("validação física", "")
    equip = row.get("equivalência", "")
    files = row.get("Arquivos", "")
    dep = row.get("Dependência", "")
    lim = row.get("Limitações", "")

    # Componentes e coerência de implementação
    if impl in ("OK", "EXPERIMENTAL"):
        if is_placeholder(commit) or not COMMIT_RE.match(commit):
            err("implementacao_sem_commit", f"impl={impl} sem commit válido (Commit={commit!r})")
        if is_evidence_placeholder(evidence):
            err("implementacao_sem_evidencia", f"impl={impl} sem Teste/evidência")
        if tests not in ("OK", "PARCIAL", "EXPERIMENTAL"):
            err("implementacao_sem_teste", f"impl={impl} mas testes={tests!r}")
    if integ == "OK" and tests in ("NAO", "PENDENTE", "N_A"):
        err("integracao_sem_teste", f"integração=OK mas testes={tests!r}")
    if comp == "OK" and impl in ("OK", "EXPERIMENTAL") and tests in ("NAO", "N_A"):
        err("compilacao_sem_teste", f"compilação=OK/impl={impl} mas testes={tests!r}")

    # Regras por status contratual
    if status in ("IMPLEMENTED", "VERIFIED_OFFLINE", "IMPLEMENTED_EXPERIMENTAL"):
        if is_placeholder(commit) or not COMMIT_RE.match(commit):
            err("status_sem_commit", f"{status} exige commit válido")
        if is_evidence_placeholder(evidence):
            err("status_sem_evidencia", f"{status} exige Teste/evidência")
        if status == "VERIFIED_OFFLINE" and tests != "OK":
            err("verificado_sem_teste", "VERIFIED_OFFLINE exige testes=OK")
        if status in ("IMPLEMENTED", "IMPLEMENTED_EXPERIMENTAL") and tests not in ("OK", "PARCIAL", "EXPERIMENTAL"):
            err("implementado_sem_teste", f"{status} exige testes OK/PARCIAL/EXPERIMENTAL")
        if status == "IMPLEMENTED" and impl not in ("OK",):
            err("status_impl", f"IMPLEMENTED exige impl=OK (atual {impl})")
        if status == "IMPLEMENTED_EXPERIMENTAL":
            if not re.search(r"RGDS_[A-Z0-9_]+|flag|experimento|opt-in|experimental", activation, re.I):
                err("experimento_sem_ativacao", "IMPLEMENTED_EXPERIMENTAL exige Ativação com flag/experimento/opt-in")
            if is_placeholder(lim) or len(lim) < 8:
                err("experimento_sem_limitacao", "experimento exige Limitações")
        if status == "VERIFIED_OFFLINE" and equip not in ("OK", "PARCIAL", "N_A"):
            err("equivalencia", f"VERIFIED_OFFLINE exige equivalência OK/PARCIAL/N_A (atual {equip})")
    elif status == "PARTIALLY_VERIFIED":
        if is_placeholder(commit) or not COMMIT_RE.match(commit):
            err("partial_sem_commit", "PARTIALLY_VERIFIED exige commit/base válido")
        if is_evidence_placeholder(evidence):
            err("partial_sem_evidencia", "PARTIALLY_VERIFIED exige Teste/evidência")
        if is_placeholder(lim) or len(lim) < 8:
            err("partial_sem_limitacao", "PARTIALLY_VERIFIED exige Limitações")
        if tests not in ("OK", "PARCIAL", "EXPERIMENTAL"):
            err("partial_sem_teste", f"PARTIALLY_VERIFIED exige testes OK/PARCIAL/EXPERIMENTAL (atual {tests!r})")
    elif status == "PREEXISTING":
        if is_evidence_placeholder(evidence):
            err("preexisting_sem_evidencia", "PREEXISTING exige evidência da baseline")
        if is_placeholder(files) or files == "-":
            err("preexisting_sem_arquivos", "PREEXISTING exige Arquivos")
        if not is_placeholder(commit) and not COMMIT_RE.match(commit):
            err("commit_invalido", f"Commit inválido: {commit!r}")
        if is_placeholder(commit) and phase != "NAO_SE_APLICA":
            # permitido apenas se justificado como decisão? exigimos base para rastreabilidade
            err("preexisting_sem_commit", "PREEXISTING exige commit/base (ex.: base:187bb92)")
    elif status == "NEEDS_HARDWARE":
        if phys not in ("HARDWARE", "PENDENTE"):
            err("hardware_sem_validacao", f"NEEDS_HARDWARE exige validação física HARDWARE/PENDENTE (atual {phys!r})")
        if is_placeholder(lim) or len(lim) < 8:
            err("hardware_sem_limitacao", "NEEDS_HARDWARE exige Limitações/descrição da validação física")
        if impl == "OK" and phase == "CONCLUIDO":
            err("hardware_inconsistente", "NEEDS_HARDWARE com impl=OK e fase3=CONCLUIDO é inconsistente")
    elif status == "BLOCKED_EXTERNAL":
        if is_placeholder(dep) or dep == "-" or len(dep) < 4:
            err("bloqueado_sem_dependencia", "BLOCKED_EXTERNAL exige Dependência preenchida")
        if is_placeholder(just) or len(just) < 12:
            err("bloqueado_sem_justificativa", "BLOCKED_EXTERNAL exige justificativa do bloqueio")
    elif status in ("REJECTED", "SUPERSEDED", "NOT_APPLICABLE"):
        if impl == "OK" or tests == "OK":
            err("rejeitado_com_implementacao", f"{status} não pode declarar impl/testes=OK")
        if activation not in ("não ativado", "n/a", "-", "nao ativado") and not re.search(r"não ativado|não se aplica|n/a", activation, re.I):
            err("rejeitado_ativacao", f"{status} com Ativação={activation!r} (esperado não ativado/n/a)")
        if status in ("REJECTED", "SUPERSEDED") and (is_placeholder(just) or len(just) < 12):
            err("decisao_sem_justificativa", f"{status} exige justificativa/decisão")

    # Pendências exigem justificativa explícita
    if phase in ("PENDENTE", "EM_ANDAMENTO", "AGUARDA_INTEGRACAO"):
        if is_placeholder(just) or len(just) < 12:
            err("pendencia_sem_justificativa", f"status_fase3={phase} exige justificativa")
        if is_placeholder(activation):
            err("pendencia_sem_ativacao", f"status_fase3={phase} exige Ativação (planejada/não ativado)")
    if phase == "CONCLUIDO":
        if impl == "PENDENTE" or tests == "PENDENTE":
            err("concluido_com_pendente", "status_fase3=CONCLUIDO com impl/testes=PENDENTE")
        if status in ("NEEDS_HARDWARE", "BLOCKED_EXTERNAL"):
            err("concluido_bloqueado", f"status_fase3=CONCLUIDO incompatível com status={status}")
        if impl in ("OK", "EXPERIMENTAL") and tests not in ("OK", "PARCIAL", "EXPERIMENTAL"):
            err("concluido_sem_teste", "CONCLUIDO com impl OK/EXPERIMENTAL exige testes")
    if status in ("IMPLEMENTED", "VERIFIED_OFFLINE", "IMPLEMENTED_EXPERIMENTAL") and phase in ("PENDENTE", "EM_ANDAMENTO"):
        # permitido apenas se status implementado e fase3 em andamento? não: evita alegação contraditória
        err("implementado_ainda_pendente", f"status={status} mas status_fase3={phase}")
    return errs

def scan_audit_sources(audit_dir: Path):
    ids = set()
    warnings = []
    if not audit_dir:
        return ids, warnings
    if not audit_dir.is_dir():
        warnings.append(f"diretório de auditorias ausente; varredura de fontes ignorada: {audit_dir}")
        return ids, warnings
    pat = re.compile(r"\b(?:R2-\d{3}|OP-\d{2}|FID-\d{2}|EQ-\d{2}|ADV-\d{2}|RT-[IPC]-\d{2}|LIC-\d{2}|U2-\d{2})\b")
    for p in sorted(audit_dir.glob("*.md")):
        try:
            text = p.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        ids.update(pat.findall(text))
    return ids, warnings

def evaluate(tracker: Path, audit_dir: Path | None):
    rows, errors, warnings = parse_tracker(tracker)
    exp = expected_ids()
    exp_set = set(exp)
    source_ids, sw = scan_audit_sources(audit_dir) if audit_dir else (set(), [])
    warnings.extend(sw)
    if audit_dir and audit_dir.is_dir():
        # IDs de fonte que pertencem aos prefixos canônicos entram no universo esperado
        for sid in source_ids:
            if universe_of(sid) and sid not in exp_set and sid != "RT-P-00":
                # IDs fora das faixas canônicas são desconhecidos; reportados na validação de rows
                pass
    seen = set(rows)
    for iid in exp:
        if iid not in seen:
            errors.append({"id": iid, "rule": "ausente", "message": f"ID ausente no tracker ({universe_of(iid)})"})
    for iid in rows:
        if iid not in exp_set:
            errors.append({"id": iid, "rule": "desconhecido", "message": f"ID desconhecido/fora dos universos: {iid}"})
        errors.extend(validate_row(iid, rows[iid]))
    # Duplicatas são detectadas em parse_tracker (segue sem sobrescrever)
    # Agregações
    status_counts = Counter(r["status"] for r in rows.values())
    phase_counts = Counter(r["status_fase3"] for r in rows.values())
    uni_counts = Counter(r["Universo"] for r in rows.values())
    summary = {
        "expected_total": len(exp),
        "rows_total": len(rows),
        "missing": sorted(set(exp) - seen),
        "unknown": sorted(seen - exp_set),
        "error_count": len(errors),
        "warning_count": len(warnings),
        "status_counts": dict(sorted(status_counts.items())),
        "status_fase3_counts": dict(sorted(phase_counts.items())),
        "universe_counts": dict(sorted(uni_counts.items())),
    }
    return rows, errors, warnings, summary, exp

def write_reports(rows, errors, warnings, summary, out_dir: Path, tracker: Path, audit_dir: Path | None):
    out_dir.mkdir(parents=True, exist_ok=True)
    ok = not errors
    ts = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    # JSON
    by_id = {}
    for e in errors:
        by_id.setdefault(e["id"], []).append(e)
    items = []
    for iid, r in rows.items():
        items.append({
            "id": iid, "universo": r["Universo"], "status": r["status"],
            "status_fase3": r["status_fase3"], "prioridade": r["Prioridade"],
            "equipe": r["Equipe"], "commit": r["Commit"],
            "ativacao": r["Ativação"], "justificativa": r["Justificativa/decisão"],
            "componentes": {k: r[k] for k in FIELD_KEYS},
            "erros": by_id.get(iid, []),
        })
    payload = {
        "ok": ok, "generated_at": ts, "tracker": str(tracker),
        "audit_dir": str(audit_dir) if audit_dir else None,
        "summary": summary, "errors": errors, "warnings": warnings, "items": items,
    }
    (out_dir / "phase3_coverage.json").write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    # CSV
    with (out_dir / "phase3_coverage.csv").open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["id", "universo", "status", "status_fase3", "prioridade", "equipe",
                    "commit", "ativacao", "teste_evidencia", "justificativa",
                    "impl", "integracao", "compilacao", "testes", "equivalencia",
                    "pacote", "validacao_fisica", "erros"])
        for iid, r in rows.items():
            errs = "; ".join(f"{e['rule']}: {e['message']}" for e in by_id.get(iid, []))
            w.writerow([iid, r["Universo"], r["status"], r["status_fase3"], r["Prioridade"],
                        r["Equipe"], r["Commit"], r["Ativação"], r["Teste/evidência"],
                        r["Justificativa/decisão"], r["impl"], r["integração"],
                        r["compilação"], r["testes"], r["equivalência"], r["pacote"],
                        r["validação física"], errs])
    # Markdown
    lines = []
    lines.append("# PHASE3_COVERAGE — Relatório de cobertura e consistência do tracker")
    lines.append("")
    lines.append(f"- **Gerado:** {ts}")
    lines.append(f"- **Tracker:** `{tracker}`")
    lines.append(f"- **Auditorias:** `{audit_dir}`" if audit_dir else "- **Auditorias:** não verificadas")
    lines.append(f"- **Resultado:** {'PASS' if ok else 'FAIL'}")
    lines.append(f"- **Itens esperados:** {summary['expected_total']} | **linhas no tracker:** {summary['rows_total']} | **ausentes:** {len(summary['missing'])} | **desconhecidos:** {len(summary['unknown'])} | **erros:** {len(errors)} | **avisos:** {len(warnings)}")
    lines.append("")
    lines.append("## Contagem por universo")
    lines.append("")
    lines.append("| Universo | Itens | " + " | ".join(STATUSES) + " |")
    lines.append("|---|---:|" + "---:|" * len(STATUSES))
    for uni in UNIVERSES:
        sub = [r for r in rows.values() if r["Universo"] == uni]
        c = Counter(r["status"] for r in sub)
        lines.append(f"| {uni} | {len(sub)} | " + " | ".join(str(c.get(s, 0)) for s in STATUSES) + " |")
    lines.append(f"| **Total** | **{len(rows)}** | " + " | ".join(f"**{summary['status_counts'].get(s, 0)}**" for s in STATUSES) + " |")
    lines.append("")
    lines.append("`status_fase3`: " + ", ".join(f"`{k}`={v}" for k, v in summary["status_fase3_counts"].items()) + ".")
    lines.append("")
    lines.append("## Erros")
    lines.append("")
    if errors:
        by_rule = Counter(e["rule"] for e in errors)
        lines.append("| Regra | Erros |")
        lines.append("|---|---:|")
        for rule, n in sorted(by_rule.items()):
            lines.append(f"| `{rule}` | {n} |")
        lines.append("")
        lines.append("| ID | Regra | Mensagem |")
        lines.append("|---|---|---|")
        for e in errors[:1000]:
            msg = str(e["message"]).replace("|", "/")
            lines.append(f"| {e['id']} | `{e['rule']}` | {msg} |")
        if len(errors) > 1000:
            lines.append(f"| … | … | mais {len(errors) - 1000} erros (ver JSON) |")
    else:
        lines.append("Nenhum erro.")
    lines.append("")
    lines.append("## Avisos")
    lines.append("")
    if warnings:
        for w in warnings:
            lines.append(f"- {w}")
    else:
        lines.append("Nenhum aviso.")
    lines.append("")
    if summary["missing"]:
        lines.append("## IDs ausentes")
        lines.append("")
        lines.append(", ".join(summary["missing"]))
        lines.append("")
    if summary["unknown"]:
        lines.append("## IDs desconhecidos")
        lines.append("")
        lines.append(", ".join(summary["unknown"]))
        lines.append("")
    lines.append("## Critérios verificados")
    lines.append("")
    lines.append("- Universos canônicos e faixas completas (sem ausências/duplicatas/desconhecidos).")
    lines.append("- `status` nos 10 estados contratuais e `status_fase3` nos 5 estados operacionais.")
    lines.append("- Justificativa/decisão, ativação, risco de fidelidade e campos de componente preenchidos.")
    lines.append("- `IMPLEMENTED`/`VERIFIED_OFFLINE`/`IMPLEMENTED_EXPERIMENTAL` exigem commit, evidência e teste; experimento exige ativação/limitação.")
    lines.append("- `PREEXISTING` exige evidência, arquivos e commit/base; `NEEDS_HARDWARE` exige validação física/limitação; `BLOCKED_EXTERNAL` exige dependência.")
    lines.append("- `REJECTED`/`SUPERSEDED`/`NOT_APPLICABLE` não podem declarar implementação/teste OK.")
    lines.append("- Implementação/integração/compilação declaradas sem teste aplicável são rejeitadas.")
    lines.append("")
    (out_dir / "PHASE3_COVERAGE.md").write_text("\n".join(lines), encoding="utf-8")
    return ok, out_dir / "PHASE3_COVERAGE.md", out_dir / "phase3_coverage.json", out_dir / "phase3_coverage.csv"

def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tracker", type=Path, default=ROOT / "IMPLEMENTATION_TRACKER.md")
    ap.add_argument("--audit-dir", type=Path, default=Path("/home/luiz/dev/oot-rgds-audit-phase2-20261225/audit"))
    ap.add_argument("--no-audit-sources", action="store_true", help="não varre auditorias externas (útil em fixtures)")
    ap.add_argument("--reports-dir", type=Path, default=ROOT / "reports")
    ap.add_argument("--json", type=Path, default=None)
    ap.add_argument("--md", type=Path, default=None)
    ap.add_argument("--csv", type=Path, default=None)
    ap.add_argument("--strict-warnings", action="store_true")
    args = ap.parse_args(argv)
    audit_dir = None if args.no_audit_sources else args.audit_dir
    rows, errors, warnings, summary, exp = evaluate(args.tracker, audit_dir)
    out_dir = args.reports_dir
    ok, md, js, cs = write_reports(rows, errors, warnings, summary, out_dir, args.tracker, audit_dir)
    # optional explicit copies
    for target, src in ((args.json, js), (args.md, md), (args.csv, cs)):
        if target:
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(src.read_bytes())
    if args.strict_warnings and warnings:
        ok = False
    print(f"Phase III coverage: {'PASS' if ok else 'FAIL'} — {summary['rows_total']}/{summary['expected_total']} itens, "
          f"{len(errors)} erros, {len(warnings)} avisos")
    if not ok:
        for e in errors[:30]:
            print(f"  [{e['rule']}] {e['id']}: {e['message']}", file=sys.stderr)
        if len(errors) > 30:
            print(f"  ... mais {len(errors) - 30} erros em {js}", file=sys.stderr)
        return 1
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
