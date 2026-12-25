#!/usr/bin/env python3
"""Gera IMPLEMENTATION_TRACKER.md a partir das auditorias da Fase 2/Fase 1.

Uso:
  python3 tools/phase3/generate_tracker.py \
      --audit-dir /home/luiz/dev/oot-rgds-audit-phase2-20261225/audit \
      --phase1-audit-dir /home/luiz/dev/oot-rgds-audit-20261225/audit \
      --out IMPLEMENTATION_TRACKER.md

O tracker gerado é um ponto de partida auditável: o lead atualiza ao final
da integração (ver nota no topo do Markdown). Nenhum ID é omitido.
"""
from __future__ import annotations
import argparse
import re
from collections import Counter, OrderedDict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HEADER = [
    "ID", "Universo", "Frente/descrição", "Prioridade", "Dependência",
    "Equipe", "Arquivos", "status", "status_fase3", "Commit",
    "Teste/evidência", "Limitações", "Risco fidelidade", "Ativação",
    "Justificativa/decisão", "impl", "integração", "compilação", "testes",
    "equivalência", "pacote", "validação física",
]
STATUS = [
    "PREEXISTING", "IMPLEMENTED", "IMPLEMENTED_EXPERIMENTAL",
    "VERIFIED_OFFLINE", "PARTIALLY_VERIFIED", "NEEDS_HARDWARE",
    "BLOCKED_EXTERNAL", "REJECTED", "SUPERSEDED", "NOT_APPLICABLE",
]
BASE_COMMIT = "base:187bb92"


def clean(text, limit=280):
    s = str(text or "").replace("\r", " ").replace("\n", " ")
    s = s.replace("|", "/").replace("**", "")
    s = re.sub(r"\s+", " ", s).strip()
    if len(s) > limit:
        s = s[: limit - 1].rstrip() + "…"
    return s or "-"


def cells(line):
    s = line.strip()
    if s.startswith("|"):
        s = s[1:]
    if s.endswith("|"):
        s = s[:-1]
    return [c.strip().replace("\\|", "/") for c in s.split("|")]


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="replace")


def extract_paths(text, limit=8):
    found = []
    for m in re.finditer(r"`([^`]+)`", text):
        token = m.group(1).strip()
        if "/" in token and not token.startswith(("http", "-D", "-I", "-W")):
            token = re.sub(r":.*$", "", token)
            token = re.sub(r"^.*?:", "", token) if re.match(r"^[\w./-]+:\d", token) else token
            if token not in found and len(token) < 160:
                found.append(token)
        if len(found) >= limit:
            break
    if not found:
        for m in re.finditer(r"(?<![\w`])((?:port|tools|tests|docs|contracts|src|include|evidence|models|experiments|projects|BananaLinux|donor)[\w./-]+\.(?:c|h|py|sh|md|json|yml|patch|txt))", text):
            if m.group(1) not in found:
                found.append(m.group(1))
            if len(found) >= limit:
                break
    return clean(", ".join(found), 220) if found else "-"


def norm_prio(value, default="P2"):
    m = re.search(r"\bP([0-4])\b", str(value or ""))
    if m:
        return "P" + m.group(1)
    return default


def infer_team(text):
    t = str(text or "").lower()
    if any(k in t for k in ("kms", "scanout", "crtc", "vop2", "reflect_y", "in_fence", "egl_imagem", "eglimeg", "egl_image", "lights", "lower independente", "post-pass", "damage", "buffer_age", "partial_update", "flip")):
        return "kms"
    if any(k in t for k in ("áudio", "audio", "pcm", "adpcm", "envmix", "mixer", "alsa", "pump", "clock", "pacing", "budget", "fila", "swap", "poll", "stat(\"config\")", "launcher", "sram", "fsync", "exfat", "suspend", "input", "touch", "evdev", "telemetria", "stderr", "latência", "latency", "malloc")):
        return "runtime"
    if any(k in t for k in ("shader", "glsl", "clamp", "dither", "filtro", "filter", "textura", "texture", "tmem", "rgba8", "alpha", "combiner", "cc9", "material", "vertex", "gbi", "replay", "record", "culling", "dec", "overdraw", "pass", "compose", "clear", "invalidate", "glclear", "gles", "render", "sampler", "fg", "fg)")):
        return "shaders"
    if any(k in t for k in ("donor", "z_kankyo", "z_lights", "camera", "actor", "game", "s2dex", "fid-16")):
        return "donor"
    if any(k in t for k in ("flag", "-mtune", "-os", "build", "compilador", "mesa", "panfrost", "bifrost", "kraid", "mali", "energia", "governador", "resolução", "default de resolução", "perfil")):
        return "profiles"
    if any(k in t for k in ("licen", "release público", "proveniência", "g6")):
        return "lead"
    return "tooling"


# --------------------------------------------------------------------------
# Parsers das auditorias
# --------------------------------------------------------------------------
def parse_r2(audit: Path):
    items = OrderedDict()
    text = read(audit / "PERFORMANCE_OPPORTUNITIES_R2.md")
    in_main = False
    for line in text.splitlines():
        if line.startswith("### 2.1"):
            in_main = True
            continue
        if line.startswith("### 2.2"):
            in_main = False
            continue
        m = re.match(r"^\|\s*\*\*(R2-\d{3})\*\*\s*\|", line)
        if not m:
            continue
        rid = m.group(1)
        c = cells(line)
        c = [x for x in c if x != ""] if c and c[-1] == "" else c
        # Remove possible trailing empty caused by trailing pipe
        while c and c[-1] == "":
            c.pop()
        if in_main and len(c) >= 12:
            cols = ["id", "title", "origem", "base", "mecanismo", "novo_custo",
                    "impacto", "dep", "fidelidade", "esforco", "evidencia", "recomendacao"]
            row = dict(zip(cols, c[:12]))
        elif len(c) >= 5:
            cols = ["id", "title", "base", "fidelidade", "recomendacao"]
            row = dict(zip(cols, c[:5])); row.update({"origem": "", "mecanismo": "", "novo_custo": "", "impacto": "", "dep": "", "esforco": "", "evidencia": c[2] if len(c) > 2 else ""})
        else:
            continue
        row["universe"] = "R2"
        row["priority"] = norm_prio(row.get("recomendacao", ""), "P2")
        row["desc"] = row.get("title", "")
        row["dep_text"] = row.get("dep", "") or "-"
        row["files"] = extract_paths(" ".join(c))
        row["source_summary"] = clean(row.get("recomendacao") or row.get("base") or row.get("title"), 240)
        row["limitations"] = clean(row.get("evidencia") or row.get("fidelidade") or row.get("base"), 220)
        row["fidelity_risk"] = clean(row.get("fidelidade") or "ver auditoria R2", 180)
        items[rid] = row
    return items


def parse_op(audit: Path):
    items = OrderedDict()
    text = read(audit / "PHASE1_RECONCILIATION.md")
    for line in text.splitlines():
        m = re.match(r"^\|\s*\*\*(OP-\d{2})\*\*\s*\|", line)
        if not m:
            continue
        c = cells(line)
        while c and c[-1] == "":
            c.pop()
        if len(c) < 7:
            continue
        row = dict(zip(["id", "title", "estado", "nuance", "evidencia", "acao", "prio"], c[:7]))
        row["universe"] = "OP"
        row["priority"] = norm_prio(row.get("prio", ""), "P2")
        row["desc"] = row["title"]
        row["dep_text"] = clean(row.get("nuance", ""), 180) or "-"
        row["files"] = extract_paths(row.get("evidencia", "") + " " + row.get("nuance", ""))
        row["source_summary"] = clean(row.get("acao") or row.get("estado"), 240)
        row["limitations"] = clean(row.get("evidencia"), 220)
        row["fidelity_risk"] = clean(row.get("nuance"), 180)
        items[m.group(1)] = row
    return items


def parse_fid(audit: Path):
    items = OrderedDict()
    text = read(audit / "FIDELITY_AND_EQUIVALENCE.md")
    for line in text.splitlines():
        m = re.match(r"^\|\s*(FID-\d{2})\s*\|", line)
        if not m:
            continue
        c = cells(line)
        while c and c[-1] == "":
            c.pop()
        if len(c) < 5:
            continue
        row = dict(zip(["id", "estado", "estrategia", "offline", "fisica"], c[:5]))
        row["universe"] = "FID"
        row["priority"] = "P0" if m.group(1) in ("FID-01", "FID-13", "FID-15", "FID-16") else "P2"
        row["desc"] = row["estado"]
        row["dep_text"] = clean(row.get("fisica", ""), 150)
        row["files"] = extract_paths(row.get("estrategia", ""))
        row["source_summary"] = clean(row.get("estrategia"), 250)
        row["limitations"] = clean(row.get("offline", "") + "; físico: " + row.get("fisica", ""), 220)
        row["fidelity_risk"] = clean(row.get("estado"), 180)
        items[m.group(1)] = row
    # EQ findings
    eq = OrderedDict()
    text = read(audit / "FIDELITY_AND_EQUIVALENCE.md")
    parts = re.split(r"\n### (EQ-\d{2}) — ", text)
    for i in range(1, len(parts), 2):
        eid, body = parts[i], parts[i + 1]
        title = body.splitlines()[0].strip()
        def field(name):
            mm = re.search(r"- \*\*" + re.escape(name) + r":\*\*(.*?)\n", body)
            return clean(mm.group(1).strip(), 240) if mm else ""
        row = {
            "id": eid, "universe": "EQ", "priority": norm_prio(field("Recomendação/prioridade"), "P1"),
            "desc": title, "dep_text": clean(field("Dependências/conflitos"), 180) or "-",
            "files": extract_paths(body), "source_summary": field("Recomendação/prioridade") or title,
            "limitations": field("Limitações") or field("Evidência/confiança"),
            "fidelity_risk": field("Risco fidelidade"),
        }
        eq[eid] = row
    return items, eq


def parse_adv(audit_phase1: Path):
    items = OrderedDict()
    p = audit_phase1 / "ADVERSARIAL_REVIEW.md"
    if not p.exists():
        return items
    for line in read(p).splitlines():
        m = re.match(r"^\|\s*\*{0,2}(ADV-\d{2})\*{0,2}\s*\|", line)
        if not m:
            continue
        c = cells(line)
        while c and c[-1] == "":
            c.pop()
        if len(c) < 4:
            continue
        row = dict(zip(["id", "title", "verdict", "note"], c[1:4]))
        row.update({"universe": "ADV", "priority": "P1",
                    "desc": c[1], "dep_text": clean(c[3], 180) or "-",
                    "files": extract_paths(line),
                    "source_summary": clean(c[2] + ": " + c[3], 240),
                    "limitations": clean(c[3], 220), "fidelity_risk": clean(c[2], 180)})
        items[m.group(1)] = row
    return items


def parse_rt(audit: Path):
    items = OrderedDict()
    text = read(audit / "ADVERSARIAL_REVIEW.md")
    for line in text.splitlines():
        m = re.match(r"^\|\s*\*\*((RT-[IPC])-\d{2})\*\*\s*\|", line)
        if not m:
            continue
        # RT-P-00 is the architecture synthesis, not one of the 52 findings.
        if m.group(1) == "RT-P-00":
            continue
        c = cells(line)
        while c and c[-1] == "":
            c.pop()
        rid = m.group(1)
        if rid.startswith("RT-I") and len(c) >= 7:
            row = dict(zip(["id", "claim", "evidence", "verdict", "state", "impact", "prio"], c[:7]))
        elif rid.startswith("RT-C") and len(c) >= 6:
            row = dict(zip(["id", "claim", "evidence", "verdict", "state", "prio"], c[:6]))
            row["impact"] = row.get("state", "")
        else:
            row = dict(zip(["id", "claim", "evidence", "verdict", "state", "impact", "prio"], c[:7]))
        row["universe"] = "RT-" + rid[3]
        row["priority"] = norm_prio(row.get("prio", ""), "P2")
        row["desc"] = row.get("claim", "")
        row["dep_text"] = clean(row.get("impact") or row.get("state"), 160) or "-"
        row["files"] = extract_paths(line)
        row["source_summary"] = clean(row.get("verdict", ""), 240)
        row["limitations"] = clean(row.get("evidence", ""), 220)
        row["fidelity_risk"] = clean(row.get("verdict", ""), 180)
        items[rid] = row
    return items


def parse_lic(audit: Path):
    items = OrderedDict()
    text = read(audit / "SOURCE_AND_VERSION_INVENTORY.md")
    for line in text.splitlines():
        m = re.match(r"^\|\s*\*\*(LIC-\d{2})\*\*\s*\|", line)
        if not m:
            continue
        c = cells(line)
        while c and c[-1] == "":
            c.pop()
        row = dict(zip(["id", "risco", "evidencia", "bloqueio"], c[:4]))
        row.update({"universe": "LIC", "priority": "P0", "desc": row.get("risco", ""),
                    "dep_text": clean(row.get("bloqueio", ""), 160) or "-",
                    "files": extract_paths(row.get("evidencia", "")),
                    "source_summary": clean(row.get("bloqueio", "") or row.get("risco", ""), 240),
                    "limitations": clean(row.get("evidencia", ""), 220),
                    "fidelity_risk": "licença/proveniência bloqueia release público (G6)"})
        items[m.group(1)] = row
    return items


def parse_u2(audit: Path):
    items = OrderedDict()
    text = read(audit / "KNOWN_UNKNOWNS.md")
    # Section priority
    section_prio = {}
    cur = "P2"
    pos = 0
    prio_marks = []
    for m in re.finditer(r"^### (P[0-3]) —", text, re.M):
        prio_marks.append((m.start(), m.group(1)))
    def priority_at(idx):
        val = "P2"
        for start, p in prio_marks:
            if start <= idx:
                val = p
        return val
    for m in re.finditer(r"^#### (U2-\d{2}) — (.*?)\n(.*?)(?=\n#### U2-|\n### |\Z)", text, re.S | re.M):
        uid, title, body = m.group(1), m.group(2).strip(), m.group(3)
        def field(name):
            mm = re.search(r"- \*\*" + re.escape(name) + r":\*\*(.*?)(?=\n- \*\*|\Z)", body, re.S)
            return clean(mm.group(1), 240) if mm else ""
        estado = field("Estado/evidência")
        metodo = field("Método futuro")
        crit = field("Critério de decisão")
        risco = field("Risco/limitações")
        dono = field("Dono/frente")
        row = {
            "universe": "U2", "priority": priority_at(m.start()), "desc": title,
            "dep_text": clean(dono, 160) or "campanha física futura",
            "files": extract_paths(body),
            "source_summary": clean(estado or title, 250),
            "limitations": risco or estado,
            "fidelity_risk": clean(crit, 180) or "unknown físico/condição de decisão",
            "metodo": metodo, "crit": crit,
        }
        items[uid] = row
    return items


def parse_g(audit: Path):
    items = OrderedDict()
    text = read(audit / "IMPLEMENTATION_ROADMAP.md")
    for line in text.splitlines():
        m = re.match(r"^\|\s*\*\*(G[0-7]) — (.*?)\*\*\s*\|(.*)", line)
        if not m:
            continue
        c = cells(line)
        while c and c[-1] == "":
            c.pop()
        # c: ID, gate, content, phase, status
        gate, rest = m.group(1), m.group(2)
        content = c[1] if len(c) > 1 else ""
        phase = c[2] if len(c) > 2 else ""
        status_txt = c[3] if len(c) > 3 else ""
        prio = {"G0": "P0", "G1": "P0", "G2": "P1", "G3": "P1", "G4": "P1", "G5": "P0", "G6": "P0", "G7": "P1"}[gate]
        row = {"universe": "G", "priority": prio, "desc": gate + " — " + gate,
               "dep_text": clean(phase, 140) or "transversal",
               "files": extract_paths(content), "source_summary": clean(content, 250),
               "limitations": clean(status_txt, 220) or clean(content, 220),
               "fidelity_risk": "gate transversal/bloqueia promoção/release"}
        # fix desc title from m.group(2)? m grouping: G0, gate
        row["desc"] = gate + " — " + m.group(2).strip()
        items[gate] = row
    return items


# --------------------------------------------------------------------------
# Classificação inicial (estados contratuais + status_fase3)
# --------------------------------------------------------------------------
def S(status, phase, just, *, activation=None, impl="PENDENTE", integ="PENDENTE",
      comp="PENDENTE", tests="PENDENTE", equiv="PENDENTE", pack="N_A",
      phys="N_A", commit="-", evidence="-", limitations=None, team=None,
      priority=None, **extra):
    out = dict(status=status, status_fase3=phase, just=just, activation=activation,
                impl=impl, integ=integ, comp=comp, tests=tests, equiv=equiv,
                pack=pack, phys=phys, commit=commit, evidence=evidence,
                limitations=limitations, team=team, priority=priority)
    out.update(extra)
    return out


def D(just="", phase="NAO_SE_APLICA", **kw):
    """Item de decisão/achado documental já reconciliado (sem entrega de código)."""
    return S("NOT_APPLICABLE", phase, just, activation="não ativado",
             impl="N_A", integ="N_A", comp="N_A", tests="N_A", equiv="N_A",
             pack="N_A", phys="N_A", commit="-", evidence="-", **kw)


def R(just, **kw):
    return S("REJECTED", "NAO_SE_APLICA", just, activation="não ativado",
             impl="N_A", integ="N_A", comp="N_A", tests="N_A", equiv="N_A",
             pack="N_A", phys="N_A", commit="-", **kw)


def H(just, *, evidence="auditoria Fase 2 (C2/C3/C5/C6)", limitations="validação física/censo pendente", activation="não ativado (promoção condicionada a A/B físico)", status="NEEDS_HARDWARE", phase="PENDENTE", impl="PENDENTE", tests="PENDENTE", equiv="PENDENTE", **kw):
    return S(status, phase, just, activation=activation, impl=impl,
             integ="PENDENTE", comp="PENDENTE", tests=tests, equiv=equiv,
             pack="N_A", phys="HARDWARE", commit="-", evidence=evidence,
             limitations=limitations, **kw)


def P(just, *, evidence="base 187bb92 + auditoria Fase 2", limitations="implementação/verificação pendente na Fase III", activation="prevista atrás de flag/mantida se aplicável", tests="PENDENTE", phase="PENDENTE", impl="PARCIAL", integ="PENDENTE", comp="N_A", equiv="PARCIAL", **kw):
    return S("PREEXISTING", phase, just, activation=activation, impl=impl,
             integ=integ, comp=comp, tests=tests, equiv=equiv, pack="N_A",
             phys="N_A", commit=BASE_COMMIT, evidence=evidence,
             limitations=limitations, **kw)


def B(just, *, evidence="auditoria Fase 1/2", limitations="depende de insumo/decisão externa", activation="não ativado", phase="PENDENTE", **kw):
    return S("BLOCKED_EXTERNAL", phase, just, activation=activation,
             impl="PENDENTE", integ="PENDENTE", comp="PENDENTE", tests="PENDENTE",
             equiv="PENDENTE", pack="N_A", phys="N_A", commit="-",
             evidence=evidence, limitations=limitations, **kw)


def T(just, *, evidence, limitations, commit, activation="não se aplica", impl="OK", integ="PENDENTE", comp="OK", tests="OK", equiv="N_A", pack="N_A", phys="N_A", status="PARTIALLY_VERIFIED", phase="EM_ANDAMENTO", **kw):
    kw.setdefault("team", "tooling")
    return S(status, phase, just, activation=activation, impl=impl,
             integ=integ, comp=comp, tests=tests, equiv=equiv, pack=pack,
             phys=phys, commit=commit, evidence=evidence, limitations=limitations,
             **kw)


def classify(cfg):
    """Retorna dict id -> parâmetros S(...). cfg é o commit de tooling."""
    ov = {}
    tooling_commit = cfg.get("tooling_commit", "-")

    # ---------------- R2 ----------------
    ov["R2-001"] = P("exp@187bb92 já contém as 3 proteções BananaOS 0.8.x (PREEXISTING); main/v100 ainda carecem de backport — lead decide base/convergência.", evidence="port/platform_display.c; commits 3e1b250/4e91b3c/09ff580; PHASE1_RECONCILIATION OP-01", limitations="main/v100 não corrigidos nesta branch", activation="default na baseline exp; backport pendente no main", phase="AGUARDA_INTEGRACAO")
    ov["R2-002"] = P("exp@187bb92 já contém fallback 30 Hz c48ef23 + clock_fixture (PREEXISTING); port para main pendente.", evidence="port/frame_clock.c; tests/clock_fixture.c; OP-02", limitations="main carece do fallback; não afeta meta 60 Hz", activation="default na baseline exp (30 Hz)", phase="AGUARDA_INTEGRACAO")
    ov["R2-003"] = H("Instrumentação de flip por CRTC e prova de 60 imagens distintas/s exige patch SDL/BananaOS e avaliação física; habilitador P0/P1.", limitations="sem DRM_EVENT_FLIP_COMPLETE por CRTC host_swap_hz não é FPS físico", team="kms")
    ov["R2-004"] = T("Gate offline unificado entregue em tools/phase3/run_fidelity_gate.sh e alvos Makefile da Fase III; make test baseline preexistente. Gate ainda não cobre fuzz/PCM/equivalência de outras equipes (parcial).", evidence="logs/baseline-host-test.log (173 PASS); tools/phase3/run_fidelity_gate.sh; reports/PHASE3_COVERAGE.md", limitations="testes de outras equipes (fuzz, áudio PCM, main×exp) ainda ausentes; donor/ROM condicionais", commit=tooling_commit, activation="alvo make test-fidelity / tools/phase3/run_fidelity_gate.sh")
    ov["R2-005"] = P("Base de fixtures GBI/GLES/clock existe na baseline; fuzzing determinístico, property-based e hashes golden são entrega offline da Fase III (outra equipe), ainda não implementados.", evidence="tests/clock_fixture.c; tests/gles_fixture.c; tests/donor_renderer_fixture.c", limitations="sem harness de fuzz/hashes golden no worktree", activation="prevista: testes/phase3_*_fuzz* (a definir)", tests="PENDENTE")
    ov["R2-006"] = H("FID-16 é real (glows variam 752/32768 cores; pausa 5551 envenena gZBuffer). E (buffer de pausa 153.600 B) e F (bounds OOB) são determinísticos offline; C (probe pontual) é experimental; B/D rejeitados. Implementação/promoção depende de fixture+decisão de fidelidade e campanha física.", limitations="gSunDL 4-bit não verificado; C exige fixture Panfrost; B/D rejeitados", team="donor")
    ov["R2-007"] = B("Decode CI 5→8 bits diverge main×exp em 1 LSB; falta pinar oráculo independente (Miyoo/ParaLLEl/RDP) com licença/proveniência registrada.", evidence="FID-05; EQ-03; donor-main vs donor-exp gfx_pc.c", limitations="oráculo externo/licença não disponível localmente", activation="não ativado (decisão de oráculo pendente)")
    ov["R2-008"] = H("Fixtures de clipping/culling/iluminação por pose faltam; poses intermediárias são invenção do port sem oráculo N64 e exigem validação em cenas reais/C6.", limitations="sem oráculo N64 para poses intermediárias; P1.10.4 NOT RUN", team="shaders")
    ov["R2-009"] = P("Matriz de lacunas RDP como expected_gap depende do contrato material/shader existente; documentação/testes de gaps (FID-03/06/07/08/09) ainda pendentes. Não há nova implementação de runtime.", evidence="port/rgds_material.h; port/rgds_shader_source.c; FIDELITY_CONTRACT", limitations="gaps RDP (memory-alpha, coverage real, DZ etc.) permanecem documentados sem oráculo", activation="não ativado (matriz de testes/documentação)", tests="PENDENTE", impl="PARCIAL", team="shaders")
    ov["R2-010"] = P("Governança de áudio (hash PCM bit-exato + protocolo de campanha física) ainda não está operacionalizada; base de áudio/fixtures existe.", evidence="port/runtime_audio.c; tests/native-audio*; EQ-08", limitations="sem hash PCM golden nem campanha física", activation="prevista: gate de áudio (tools/phase3/run_audio_gate.sh + testes de hash)", tests="PENDENTE", team="runtime")
    ov["R2-011"] = P("Núcleo GBI + record/replay imutável já está na baseline 187bb92; decisão é preservá-lo e não justificar nova IR/render graph por ganho de CPU.", evidence="port/gfx_rgds_gles.c; port/rgds_replay_record.c; port/rgds_replay_state.c", limitations="regressões de ordem/contrato devem ser bloqueadas por gates; sem novo código nesta branch", activation="default (núcleo existente)", phase="NAO_SE_APLICA", tests="PARCIAL", equiv="PARCIAL")
    ov["R2-012"] = B("Convergência main×exp: base de trabalho é exp@187bb92; backports para main/v100 e decisão de base de release dependem do lead/upstream (fora desta branch).", evidence="main@4c7f378 vs exp@187bb92; OP-01/02/12", limitations="main não contém bind_scoped/c48ef23/proteções 0.8.x", activation="não ativado (decisão do lead)", phase="AGUARDA_INTEGRACAO")
    ov["R2-013"] = H("1024×768/60 é limitado por t_gpu_pose (raster+compose), não por fila; confirmar exige campanha física e separação de C/F/K_eff/banda.", limitations="fifo3 prova que fila não cria capacidade; sem dados físicos novos", team="runtime")
    ov["R2-014"] = H("Censo físico integrado + A/B pareado no aparelho (C, F, K_eff, taps, miss, banda, clock/térmica) é o bloqueio P0 de decisão; nada foi medido no aparelho nesta fase.", limitations="sem SSH/ROM/campanha; números atuais são C1/C3/C4/C5")
    ov["R2-015"] = H("Custo de composição isolado e higiene do compose (fusão 2 triângulos/estado): A/B composite-only com carga conhecida pendente; 3,051 ms e 3,7 ms são inválidos.", limitations="timer query de composição inválido no Panfrost 25.0.7; custo C não medido", team="kms")
    ov["R2-016"] = H("A/B RGDS_P2R_COMPOSE_CLEAR=0/1 (invalidate × glClear) precisa de execução física com PAN_MESA_DEBUG=perf/pixels; flag existe na baseline e premissa invalidate foi corrigida.", limitations="nenhum A/B físico existe; clear app-side só é HW clear se draw_count==0", team="shaders")
    ov["R2-017"] = H("A/B discard upper depth × keep depth medindo preload.z está pendente; depth invalidate evita writeback mas preload.z permanece se draws/read+valid.data.", limitations="preload.z só desliga com patch de driver/lab; medir no aparelho", team="shaders")
    ov["R2-018"] = H("Sonda partial/damage (EGL_EXT_buffer_age/KHR_partial_update) precisa ser executada no aparelho; extensão pode não estar disponível/sem preservação de backbuffer.", limitations="probe RGDS_EGL_PROBE existe; resultado físico desconhecido", team="kms")
    ov["R2-019"] = H("Scanout direto 1:1 da superior em 1024×768 nativo (BO LINEAR + EGLImage/FBO, sem compose superior) é a principal hipótese arquitetural P1, condicional a validação física/KMS e fallback SDL.", limitations="não implementado; FBO EGLImage/fence/orientação/input/suspend não validados", team="kms")
    ov["R2-020"] = H("Validar BO LINEAR/EGLImage XRGB8888/ARGB8888 no Panfrost+VOP2 no aparelho; combinação documento/código não substitui teste físico.", limitations="formato/alpha do upper não validados no aparelho", team="kms")
    ov["R2-021"] = H("IN_FENCE_FD explícito no scanout direto é requisito de robustez do desenho proposto a validar no kernel/aparelho (não fato medido).", limitations="SDL atual funciona com PAGE_FLIP legado sem fence; requisito físico a validar", team="kms")
    ov["R2-022"] = H("Orientação/rotação do primary (ROTATE_0 × REFLECT_Y contra captura SDL e reset no close) precisa de validação física; SDL atual não seta rotation.", limitations="REFLECT_Y não é obrigatório por prova; convenção de origem XRGB/ARGB a validar", team="kms")
    ov["R2-023"] = H("Pool de BOs 3+2, retire após commit substituto e D24 scratch compartilhado dependem do backend KMS/direto e de validação de memória/flip no aparelho.", limitations="pool/retire não implementados/testados; memória longa C6", team="kms")
    ov["R2-024"] = H("Filtros/dim/overlay/captura no caminho direto exigem pós-passo dedicado ou fallback combinado quando efeitos ativos; decisão depende do KMS e de semântica pixel a validar.", limitations="sem post-pass/fallback validado", team="kms")
    ov["R2-025"] = H("Desacoplar input/touch do SDL_BANANA_PANELS (evdev/SDL hint) é requisito do backend KMS direto; validação física de input/touch/suspend pendente.", limitations="input evdev/touch acoplado ao stack SDL atual; não validado", team="kms")
    ov["R2-026"] = H("Tela inferior independente (CRTC/plano/BO próprios + FBO persistente + upscale GL NEAREST só quando dirty) é hipótese P1 condicionada a KMS e validação de skew/fidelidade.", limitations="não implementado; gate temporal UI↔topo e pose congelada em dim/snapshot não demonstrados", team="kms")
    ov["R2-027"] = H("Atualização por evento/dirty preserva frequência de conteúdo (≤20 Hz) e animações; medir frequência de UI dirty e validar em menu/pausa/transições no aparelho.", limitations="HUD/mapa/menu mudam a 20 Hz; frequência real não censusada", team="kms")
    ov["R2-028"] = H("Commit atômico coordenado e fase dos VPs (skew 6–8 ms) depende de patch VOP2 alignment não aplicado e de validação física; não afirmar skew como fato.", limitations="patch pendente em BananaLinux; skew é hipótese C6", team="kms")
    ov["R2-029"] = D("Decisão: manter dirty por linhas atual (já preexistente e suficiente); partial/damage não é requisito do v0 do caminho direto.", phase="NAO_SE_APLICA")
    ov["R2-029"]["status"] = "PREEXISTING"; ov["R2-029"]["commit"] = BASE_COMMIT; ov["R2-029"]["evidence"] = "port/rgds_compositor.c (dirty por linhas); RGDS_EGL_PROBE"; ov["R2-029"]["impl"] = "OK"; ov["R2-029"]["tests"] = "PARCIAL"
    ov["R2-030"] = P("Limites documentados (AFBC não no primary, VOP2 sem nearest, piso de scanout 377,5 MB/s) são guardas de arquitetura; validação física de formato/escala em U2-30.", evidence="pan_props.c, pan_afbc.c, rockchip_drm_vop2.c; DIRECT_SCANOUT_1024", limitations="piso de banda é modelo D4, não medição", activation="guarda documental (sem código)", phase="NAO_SE_APLICA", impl="N_A", tests="N_A", equiv="N_A", files="Mesa pan_props.c/pan_afbc.c/pan_resource.c; kernel rockchip_drm_vop2.c (auditoria)")
    ov["R2-031"] = P("Modelo de banda reproduzível (P2/models/bandwidth) mostra redução modelada 49/41/23% com scanout direto; é D4, não medição física e não está no worktree.", evidence="P2/models/bandwidth/bandwidth_model.py; results.* (auditoria)", limitations="modelo paramétrico, sem AFBC/CRC/contenção; não é FPS", activation="ferramenta de modelagem (fora do repo)", phase="NAO_SE_APLICA", impl="N_A", tests="N_A", equiv="PARCIAL")
    ov["R2-032"] = H("Textura/cache miss como possível co-limitador: medir F, taps, miss por cena no aparelho; hit histórico 95–99% não decide cenas obrigatórias.", limitations="cacheline 64/128 B não medida; composite/shadow 0 hits em logs históricos")
    ov["R2-033"] = H("Writeback em BO linear e localidade/row-miss (tile spill) não são modelados; requer medição de banda/row-miss no aparelho.", limitations="tile_spill 0/0,10 no modelo; sem medição")
    ov["R2-034"] = P("Modelo de banda reproduzível existe na auditoria (P2/models/bandwidth), com parâmetros explícitos; calibrável contra medição física futura. Fora do worktree, não verificado aqui.", evidence="P2/models/bandwidth/bandwidth_model.py; results.json/md (auditoria)", limitations="calibração/validação física pendente; artefato fora do worktree", activation="ferramenta offline", phase="PENDENTE", impl="PARCIAL", tests="PARCIAL")
    ov["R2-035"] = P("Point sampler da baseline ainda contém clamp redundante (rgds_shader_source.c:53); remoção é exata sob RGBA8/NEAREST (D1 spec + D2 host) e é entrega da equipe de shaders com fixture — não implementada neste branch.", evidence="port/rgds_shader_source.c:52-53; OP-19; RT-C-07", limitations="exige assert/teste de que só usa RGBA8/NEAREST; ganho marginal (~1 ALU)", activation="prevista atrás de flag/variante (shaders)", team="shaders")
    ov["R2-036"] = P("Clamp final CC9 da baseline ainda presente; remoção exata condicionada a intervalos [0,255] em ambas as lanes + fixture w≤0/NaN + teste de mutação; entrega da equipe de shaders.", evidence="port/rgds_shader_source.c:190-195; rgds_cc9_analysis.h; RT-C-08", limitations="não cobre NaN/Inf com w=0/cw=0; condição deve ser provada no emissor", activation="prevista atrás de flag/variante (shaders)", team="shaders")
    ov["R2-037"] = H("Texturas RGBA8UI/usampler2D exigem protótipo dual-format, A/B de AFBC/cache/upload e validação de 1 ULP em legado; perde AFBC e não é default.", limitations="R8G8B8A8_UINT ausente em panfrost_afbc_format; conflita com cache/upload normalizado", team="shaders")
    ov["R2-038"] = H("Especialização compile-time do filtro exige censo real de filtros, inclusão do filtro na chave de 96 bits e A/B Mali; variantes aumentam compilações síncronas.", limitations="filtro fora da chave 96 bits; strip/mid não cobertos; censo desligado", team="shaders")
    ov["R2-039"] = H("Desligar emissor STRIP_FILTER só se censo físico provar ausência de filtros strip; uv_batches/examined_batches históricos não provam ausência em cenas retail.", limitations="sem censo físico de filtros strip", team="shaders")
    ov["R2-040"] = P("Higiene do emissor GLSL (helpers/uniformes/statements mortos) é trabalho offline de baixo impacto; SPIR-V idêntico em 34/34 no experimento, ganho apenas de fonte/paridade. Não implementado na baseline.", evidence="port/rgds_shader_source.c; tests/shader_source_parity.py; OP-19", limitations="não é ganho de runtime; preservar paridade byte-a-byte/testes", activation="prevista: refatoração com paridade (shaders)", team="shaders")
    ov["R2-041"] = H("Bypass CPU de textura constante é D1-domain pós-decode, mas prevalência é desconhecida e exige detecção/invalidação em TexSubImage/upload e censo físico.", limitations="prevalência não medida; precisa flag de constância na identidade da geração", team="shaders")
    ov["R2-042"] = H("Alpha-pass derivado (remover THRESHOLD/CYCLE0/COVERAGE32 com alpha constante) tem prova offline de 4,7M casos, mas examined_batches=0 nos logs: prevalência desconhecida e ativação global vetada sem censo.", limitations="nenhuma prevalência física; log histórico examined_batches=0", team="shaders")
    ov["R2-043"] = R("Forma atual de identidade/replace por alpha FINAL constante 0/255 rejeitada: alpha final é alterado após o combiner (ALPHA_CVG_ONE/OPT_ALPHA/BLEND_*); reabertura só com prova do alpha final pós-substituições + fixture.")
    ov["R2-044"] = R("Fusão same-UV/dual-sampler: uv_batches=0 em 4 logs históricos; Panfrost não funde textureLod(...,0); reabrir apenas com censo que mostre UVs iguais frequentes.")
    ov["R2-045"] = H("Vertex shader de 3 atributos + 3 VAOs (remover replay_pose) é D1 (mesmos bytes), mas vertex/tiler histórico ≤6,7% e P2.8.5 veta packing/orphan sem dado no device; condicionado a A/B físico.", limitations="sem A/B no Mali; ganho de fragmento nulo", team="shaders")
    ov["R2-046"] = P("Escala de dither como uniforme (SHAD-08) muda SPIR-V (368/47→364/45 no harness) e exige validação de ULP/fidelidade; não implementado na baseline.", evidence="port/rgds_shader_source.c (rdp_width/rdp_scale); variante B no audit", limitations="ganho marginal; requer fixture de dither/ULP e paridade", activation="prevista atrás de variante (shaders)", team="shaders")
    ov["R2-047"] = P("Material graph útil = analisador offline + variantes exatas (não runtime): base de análise material/cc9 existe, ferramenta offline de variantes ainda pendente; não generalizar em runtime.", evidence="port/rgds_shader_source.c; rgds_cc_key.h; rgds_cc9_analysis.h; tests/material_key_fixture.c", limitations="ferramenta de build/verificação; sem runtime genérico", activation="prevista: analisador offline (shaders/tooling)", team="shaders")
    ov["R2-048"] = P("Culling/elisões exatos já existem na baseline (clip_rej/bbox/G_CULLDL/alisões seguras); manter e não contar como overdraw. Nenhuma ação de código pendente.", evidence="port/rgds_replay_record.c; rgds_alpha_proof.h; gfx_rgds_gles.c", limitations="elisões só cobrem premissas sintáticas provadas; preservar por testes", activation="default (preexistente)", phase="NAO_SE_APLICA", tests="PARCIAL", equiv="PARCIAL")
    ov["R2-049"] = P("Rejeição conservadora por scissor pós-NDC é pesquisa P3 (oráculo amostral 4000 trials, 0 falsos negativos), explicitamente NÃO default; manter protótipo no laboratório, sem promoção sem prova exaustiva/censo.", evidence="experiments/overdraw/visibility_oracle.py (auditoria); port/gfx_rgds_gles.c audit_scissor", limitations="amostral; não cobre w≤0/NaN/bordas; não é default", activation="não ativado (pesquisa P3)", phase="NAO_SE_APLICA", tests="PARCIAL", equiv="PARCIAL", team="shaders")
    ov["R2-050"] = H("Culling por pose/sala/portais não tem oráculo N64 para poses intermediárias; P1.10.4 NOT RUN e S2DEX sem geometria de sala; condicionado a A/B/cenas reais.", limitations="sem oráculo N64/poses intermediárias; risco de pop-in/falso negativo", team="shaders")
    ov["R2-051"] = H("Comparar descritores de tile antes de marcar textures_changed é mecanismo C2 não implementado; magnitude D3 física não demonstrada e condicionada a censo/fixture; não somar com OP-21/22.", limitations="cache hit histórico 95–99% não mede uploads evitáveis", team="donor")
    ov["R2-052"] = H("Cache de identidade textura/paleta/TMEM (índice/invalidação/revisão TLUT) é condicionado a contador de wraps/misses reais; shadow conservador preexistente.", limitations="frequência de wrap não instrumentada; risco de identidade/range", team="shaders")
    ov["R2-053"] = S("PARTIALLY_VERIFIED", "PENDENTE", "Alias DEC/comparador preexistem e contagem de binds/clears/discards foi validada (C1), mas custo real de bytes/passes (4,93 GB/1,887 GB são modelo não comprimido) não foi medido; não reordenar/remover DEC.", activation="default (alias preexistente)", impl="OK", integ="OK", comp="OK", tests="PARCIAL", equiv="PARCIAL", pack="N_A", phys="HARDWARE", commit=BASE_COMMIT, evidence="port/rgds_render_targets.c; gfx_rgds_gles.c; PASS-02/06; RT-C-15", limitations="bytes reais/AFBC/CRC não medidos; DEC split é pesquisa condicional", team="shaders")
    ov["R2-054"] = H("Cópia de depth para textura separada (PASS-06) é pesquisa para evitar alternância de FBO no DEC; custa cópia D24 3,146 MB/bloco e não é alavanca primária.", limitations="não implementado; custo de cópia e ganho não medidos", team="shaders")
    ov["R2-055"] = S("PARTIALLY_VERIFIED", "PENDENTE", "Lazy canonical funciona na baseline (depth_reads=0/materialized=0 em gameplay >320); hidden canonical 30 Hz é opt-in condicionado a FID-16/decisão de consumidor de depth e não afeta 60 Hz.", activation="lazy canonical default; hidden canonical condicionado (não ativar)", impl="PARCIAL", integ="OK", comp="OK", tests="PARCIAL", equiv="PARCIAL", pack="N_A", phys="PENDENTE", commit=BASE_COMMIT, evidence="port/frame_clock.c; gfx_rgds_gles.c; logs 7db4f8c (auditoria)", limitations="hidden canonical 30 Hz sem consumidor de depth de produção aparente; aguarda FID-16", team="shaders")
    ov["R2-056"] = P("Preview FBO 320×240 para readback 64×112 já existe e é mantido (raro/sob demanda, projeção/viewport canônicos); sem nova ação de código.", evidence="port/gfx_rgds_gles.c; rgds_render_targets.c", limitations="raro; sem custo no hot path", activation="default (preexistente)", phase="NAO_SE_APLICA", impl="OK", tests="PARCIAL", equiv="PARCIAL", team="shaders")
    ov["R2-057"] = H("Censo de plan.kind/flags de blend por cena (especialização fixed-function já existe na baseline); sem censo físico não há base para novas variantes.", limitations="censo desligado; prevalência de planos desconhecida", team="shaders")
    ov["R2-058"] = P("Prova de alpha conservadora + smoke de mutação: rgds_alpha_proof.h e alpha_proof_fixture já existem (4,7M casos, 0 unsound no audit); smoke de mutação/ALPHA_CVG_ONE ainda pendente de teste dedicado.", evidence="port/rgds_alpha_proof.h; tests/alpha_proof_fixture.c; RT-C-13", limitations="premissas sintáticas; mutações do emissor devem desligar provas", activation="default (prova preexistente)", tests="PARCIAL", equiv="PARCIAL", team="shaders")
    ov["R2-059"] = P("Render graph mínimo/planejador offline (não generalizar): protótipo/modelo na auditoria, pipeline fixo preexistente; sem implementação de runtime planejada.", evidence="port/rgds_render_targets.c; rgds_compositor.c; prototypes/pass_cost_sim.py (auditoria)", limitations="não generalizar; protótipo fora do worktree", activation="não ativado (ferramenta offline)", phase="NAO_SE_APLICA", impl="N_A", tests="N_A", equiv="PARCIAL")
    ov["R2-060"] = H("Backend GLES orientado ao tile (pass census + limpeza de estado/anexos) é guarda-chuva de pesquisa; itens concretos são R2-016/017/029/030/053/068/070 e dependem de A/B/censo físico.", limitations="nenhum ganho demonstrado; guarda-chuva sem entrega única", team="shaders")
    ov["R2-061"] = P("Estado de replay/uniforms residual (memset ReplayScope/branches) é otimização offline da equipe de shaders/replay; baseline tem rgds_replay_state/bind_scoped, remoção de resíduos não implementada.", evidence="port/rgds_replay_state.c; gfx_rgds_gles.c; OP-12/13/14", limitations="ganho CPU de submissão; não é fill; risco de contrato", activation="prevista atrás de flag/fixture (shaders)")
    ov["R2-062"] = P("Painel inferior: pintor marca retângulos/linhas dirty em vez de memcmp full-surface (307.200 B/update) é otimização CPU condicionada a perfil; upload dirty por linhas já existe na baseline.", evidence="port/rgds_panel.c:799-876,978-1086; rgds_compositor.c:88-119", limitations="custo CPU do memcmp (~0,6 MB leitura) não medido; secundário na meta 60", activation="prevista atrás de flag (runtime/shaders)", team="runtime")
    ov["R2-063"] = H("Reuso de VBO/vértices/alt poses idênticas exige fingerprint completo e decisão de contrato (câmera estática 100% vs móvel 0,36% vértices invariantes); P3/P4 condicionado a censo físico.", limitations="reuso entre poses diferentes rejeitado; só inputs byte-idênticos", team="shaders")
    ov["R2-064"] = H("Memoização CPU de material plan/decode tem custo total pequeno (~29k tri/s) e condicionado a perfil físico/A55; não é ganho relevante sem medição.", limitations="sem perfil A55; decoders só em miss/load", team="runtime")
    ov["R2-065"] = H("Decoders de textura NEON AArch64 byte-exatos têm protótipos no audit, mas implementação/validação no aparelho (perfil/miss) e bit-exatidão completa estão pendentes.", limitations="qemu não mede A55; protótipos fora do worktree", team="shaders")
    ov["R2-066"] = P("Contrato de replay/frontend + bind_scoped/verify_state/checks já existe na baseline exp@187bb92 (commit 8b5af66 e afins); backport para main e remoção de checks com flag de debug pendentes.", evidence="port/rgds_replay_state.c; port/platform_lifecycle.c; commit 8b5af66; OP-12/13", limitations="main carece de bind_scoped/verify_state robusto; GetError é contrato de testes", activation="default na baseline exp; flag de debug prevista", tests="PARCIAL", phase="AGUARDA_INTEGRACAO", team="runtime")
    ov["R2-067"] = P("Prewarm/compilação/cache de shader: cache Mesa default-on via HOME=/data/home; MESA_SHADER_CACHE_DIR é hardening opcional e prewarm especulativo foi vetado (P2.8.6). Medir shader_create_ns antes de qualquer mudança; não implementado.", evidence="run-port HOME=/data/home; Mesa disk_cache_os; OP-28", limitations="não é requisito; prewarm especulativo vetado", activation="não ativado (cache default existente)", team="profiles")
    ov["R2-068"] = P("Patch Panfrost skip preload for invalidated é laboratório opcional (83 linhas na auditoria, não aplicado); produção não depende dele. Sem implementação nesta branch.", evidence="experiments/mesa/panfrost-skip-preload-invalidated.patch (auditoria); MESA §4.3", limitations="só laboratório; exige A/B+fidelidade+upstream; não aplicado", activation="não ativado (laboratório)", phase="NAO_SE_APLICA", impl="N_A", tests="N_A", team="profiles")
    ov["R2-069"] = H("Backports Mesa/Bifrost (spill/RA se shaders reais >32 regs; correções ac23e3c6/5fd3f274; cache dir explícito) condicionados a censo real de shaders>32 regs/padrões; não há evidência de necessidade.", limitations="34 shaders modelo com 0 spills/32 regs; condicional a shaders reais", team="profiles")
    ov["R2-070"] = P("Validação do harness Bifrost (load_noperspective_varyings_pan) e PAN_MESA_DEBUG=shaders/drm-shim como diagnóstico: artefatos/harness existem na auditoria (fora do worktree); uso apenas offline/laboratório, sem garantia de device.", evidence="experiments/panfrost/ (auditoria); PAN_MESA_DEBUG=shaders", limitations="harness com warning em alguns FRAGMENT; não é prova Mali", activation="ferramenta de diagnóstico offline", tests="PARCIAL", equiv="PARCIAL", team="shaders")
    ov["R2-071"] = P("Telemetria/contadores/stderr no caminho quente (gate + buffer) é otimização de baixo risco P1 em runtime; baseline ainda mede signal ~1.594 frames/update e stderr não bufferizado; gate/buffer não implementados.", evidence="port/banana_audio.c:22-109; banana_game_loop.c; runtime_telemetry.c; OP-04/05", limitations="schema de logs precisa flag; exFAT stall é hipótese", activation="prevista atrás de flag de diagnóstico", team="runtime")
    ov["R2-072"] = P("Polls/syscalls/FS do owner (cachear stat('config') 20 Hz, ppoll lid/F2, coalescer polls): stat/ppoll existem na baseline; cache/coalescência não implementados; risco de lifecycle/input.", evidence="port/platform_ui.c:185-188; rgds_settings_store.c; banana_game_loop.c; OP-06", limitations="ganho CPU secundário; risco de lifecycle/input", activation="prevista atrás de fixture/flag (runtime)", team="runtime")
    ov["R2-073"] = H("Flags de build AArch64 (-mtune=cortex-a55, -Os seletivo; sem -O3/LTO) exigem A/B pareado ARM64/ELF completo e perfil; matriz de tamanho é indício, não decisão. Baseline usa -march=armv8-a -O2.", evidence="Makefile.native:19-20; audit/experiments/cpu/size_matrix.csv; OP-17", limitations="A/B pareado offline/device não concluído; -Os é hipótese i-cache", team="profiles")
    ov["R2-074"] = H("GBI: funções gigantes (gfx_run_dl ~13 KB, gfx_sp_tri1_impl ~12,4 KB), hot/cold e PROF_SET exigem perfil de opcodes/i-cache no A55; PROF_SET por comando escreve mesmo off (gate R2-071).", limitations="sem perfil A55; risco de refatoração em GBI", team="donor")
    ov["R2-075"] = P("Empacotamento de vértices: GCC -O2 já gera cópia vetorial; RGDS_P6_VERTEX_PACK=1 só evita comparação e não muda kernel (GCC/NEON manual 96 B iguais). Manter default 0 (preexistente).", evidence="port/rgds_replay_vertices.h:13-58; Makefile; OP-16", limitations="não é ganho de cópia; microbench host x86-64 misto", activation="default 0 (manter)", phase="NAO_SE_APLICA", tests="PARCIAL", equiv="PARCIAL", team="profiles")
    ov["R2-076"] = H("I-cache/previsão de branch/PGO é hipótese não medida; exige perfil no A55 e não há base para mudança de build.", limitations="nenhuma medição de i-cache/branches", team="profiles")
    ov["R2-077"] = P("Cache de ranges de áudio + fast-path exato + refresh em miss é P1 de baixo risco (paridade 200k no host/audit), mas não implementado na baseline: refresh_ranges ainda lê /proc/self/maps ~60×/s.", evidence="port/banana_game_loop.c:166-193; OP-03; R2-AUD-01", limitations="magnitude real do pump C6; fallback strict em miss obrigatório", activation="prevista atrás de flag/fallback (runtime)", team="runtime")
    ov["R2-078"] = H("NEON AArch64 bit-exato para mix/ADPCM/EnvMix tem paridade PASS nos 3 kernels no audit (104→56/132→104 insns), mas filtro/resample não prototipados e qemu não mede A55; A/B após R2-071/077.", limitations="A55 não medido; hash PCM obrigatório; filtro/resample pendentes", team="runtime")
    ov["R2-079"] = P("Split do pump (refresh_ranges × validação × microcódigo × submit × log) é instrumentação opt-in habilitadora, ainda não implementada na baseline; necessária antes de A/B de áudio.", evidence="port/banana_game_loop.c:160-280; port/banana_audio.c; OP-03/04/32", limitations="sem split, atribuição de custo do pump é C6", activation="prevista atrás de flag de instrumentação", team="runtime")
    ov["R2-080"] = H("Fila/prime/watermark SDL × latência/jitter: aumentar buffer mascara overload e não cura saturação; A/B auditivo/físico de PRIME_MS 32/48/64 necessário antes de mudar.", limitations="trade-off latência×jitter; fila histórica 16–28 ms", team="runtime")
    ov["R2-081"] = B("Rota ALSA 32 kHz nativa / banana_eq opt-in depende de firmware/bananad (fora do repo) e risco de mic/timbre; sem mudança em 0.8.2-rc2, não é alavanca de jogo.", evidence="BananaLinux bananad.c:1496-1533; docs/ARCHITECTURE.md; OP-37", limitations="fora do processo/repo; risco de áudio; Port3ds_AudioInit recusa taxa divergente")
    ov["R2-082"] = D("Worker de áudio/ownership de buffers/DMA/suspend: decisão explícita de NÃO escrever thread agora; condicionado a critérios objetivos pós-R2-071/077/078 e perfil físico.")
    ov["R2-082"]["status"] = "NOT_APPLICABLE"; ov["R2-082"]["just"] = "Decisão: não escrever worker de áudio agora; critérios objetivos pós-R2-071/077/078 e risco de ownership/suspend. Reavaliar só com perfil físico."
    ov["R2-083"] = H("Prazo de áudio × GPU, fase do pump e separação de deadlines: A/B barato de posição/fase do pump exigido; fase de vblank só com flip medido (OP-11).", limitations="sem flip físico/áudio xrun medido", team="runtime")
    ov["R2-084"] = H("Persistência/SRAM/log exFAT: medir fsync/write antes de qualquer worker; fsync síncrono é raro (32 KB/0,5 s) e não é gargalo demonstrado; não remover fsync/rename.", limitations="medição de exFAT não feita; risco alto de corrupção se mexer", team="runtime")
    ov["R2-085"] = P("Launcher: atalho cache-valid por selo forte + sync-saves sem segundo Python no exit é P4/baixo, fora da meta de FPS; launcher atual preexiste, otimização não implementada e exige validação forte/rollback.", evidence="tools/run-oot-banana.sh:56-63,134-196 (repo); OP-39", limitations="pode mascarar ROM/bundle errado; validação MD5 atual é forte", activation="prevista atrás de selo forte (profiles/launcher)", team="profiles")
    ov["R2-086"] = B("Firmware joypad poll-interval 5→10/16 ms + pular ADC do right stick inexistente no Plus depende de DTS/driver BananaOS (fora do repo); sem dado de ganho e risco de input.", evidence="rk3568-anbernic-rg-ds-plus.dts; rocknix-singleadc-joypad.c; OP-36", limitations="fora do repo; consumidor de input é 20 Hz; sem mudança em 0.8.2-rc2")
    ov["R2-087"] = H("Energia: A/B perfil CPU steady/schedutil piso ~1104 MHz para o Port e GPU simple_ondemand é decisão de energia/calor, não throughput; sessão longa/bateria necessária.", limitations="sem medição de energia/térmica longa; não é solução de performance", team="profiles")
    ov["R2-088"] = B("Malloc tuning glibc no run-port 1 GB (como run-3ds em 0.8.2-rc2) depende de launcher/firmware BananaOS e validação física de memória; não é ganho provado.", evidence="fix/0.8.2-rc2; run-3ds vs run-port; U2-39", limitations="fora do repo do jogo; memória 1 GB não medida")
    ov["R2-089"] = P("Budget preditivo P2.R default OFF + contrato de token/lifecycle: decisão P0 é MANTER OFF (BUDGET=0 na baseline); não reativar como default sem evidência física.", evidence="port/banana_game_loop.c:37,384-390; frame_clock.c:67-84", limitations="work-conserving/budget adaptativo pode enfileirar swaps; decisão explícita", activation="default OFF (manter)", phase="NAO_SE_APLICA", tests="PARCIAL", equiv="PARCIAL", team="runtime")
    ov["R2-090"] = P("verify_state/suspend-resume/shutdown com flip pendente existe no exp@187bb92 (platform_lifecycle/rgds_gles_verify_state), mas falta no main; backport para main pendente de integração.", evidence="port/platform_lifecycle.c; rgds_replay_state; OP-13; GLES-17", limitations="main sem verify_state robusto; suspend com flip pendente não validado fisicamente", activation="default na baseline exp; backport pendente", phase="AGUARDA_INTEGRACAO", team="runtime")
    ov["R2-091"] = H("Diagnóstico de bloqueios/head-of-line no owner (bp_wait_flips/swap) exige patch/instrumentação SDL-BananaOS e observação física; bp_wait_flips silencioso hoje.", limitations="patch SDL/banana-ui fora do repo; sem log de flip", team="runtime")
    ov["R2-092"] = H("Latência/jitter: instrumentação input→tick→present→flip e fontes exige timestamps por flip/campanha física; medições atuais não cobrem a cadeia completa.", limitations="sem timestamp de flip físico; fontes de jitter não separadas", team="runtime")
    ov["R2-093"] = R("Opção 20 Hz low-latency (apresentar canônico após record/deadline antecipada) é escolha de produto para latência, não aumenta throughput nem entrega 60 imagens distintas/s; conflita com grade/áudio-first e foi descartada para a meta.")
    ov["R2-094"] = H("Amostragem de eixos por evento SDL/ppoll para latência/input exige A/B físico e risco de lifecycle; input atual 20 Hz + latch 60 Hz preexiste.", limitations="sem medição de latência input→luz; risco de polling", team="runtime")
    ov["R2-095"] = H("glTexStorage2D (texturas imutáveis): formatos RGBA8 fixos, uploads/renames esparsos (~1/update, 99% hits); ganho provável baixo e risco de recriação/retired pool — condicionado a A/B driver.", limitations="sem medição de stalled/benefício; risco de pool", team="shaders")
    ov["R2-096"] = H("Pool de storage aposentado opt-in/reuso de nomes GL: pool existe default false (pool_reuses=0); risco de stall/reuso dependente do driver e ganho incerto, condicionado a A/B Panfrost.", limitations="risco de imutabilidade/gerações; competir com R2-052/095", team="shaders")
    ov["R2-097"] = H("S2DEX/fundo: 16 strips de 16 linhas recarregam tile/descritor (15 load/rect por fundo); hipótese de misses exige cena real/captura e não deve ser otimizada sem fixture.", limitations="sem cena real/captura; sem geometria de sala", team="donor")
    ov["R2-098"] = D("Default de resolução do exp (480×360) × doc performance.md (320×240) é decisão de produto/UX, não código de performance; lead/mantenedor decide sem alterar default nesta branch.", phase="AGUARDA_INTEGRACAO")
    ov["R2-099"] = R("Scalarização parcial de shade/bs: só 3/34 programas usam bs, driver já elimina nos outros 31; ganho nulo/regressivo (um reduz 1 op, outro aumenta OpVectorShuffle). Rejeitado.")
    ov["R2-100"] = R("Busca de identidades CC9/guardas: só floor((p+128)/256) e dobrar/reassociar são exatos; troca de sinal/ordem falha 38,9% (390.540/400.000); sem ganho novo, não adotar.")
    ov["R2-101"] = R("Reescrita inteira int do CC9: produtos cabem em int32 mas shifts de negativo em GLSL ES são dependentes de implementação; floor/256 float já exato; não testado como implementação/ganho.")
    ov["R2-102"] = P("RGDS_P2_PACKED_DITHER=1 já é default e ganho real de codegen confirmado (249/30cl/6,67cyc/2416 B vs 301/36/8,33/3152 no harness); preexistente — manter.", evidence="port/gfx_rgds_gles.h:57-59; port/rgds_shader_source.c:68; PANFROST §1", limitations="ganho de codegen C3/D5; default já ativo", activation="default (preexistente)", phase="NAO_SE_APLICA", impl="OK", integ="OK", comp="OK", tests="PARCIAL", equiv="PARCIAL", team="shaders", files="port/gfx_rgds_gles.h; port/rgds_shader_source.c")
    ov["R2-103"] = R("mediump como default é refutado: Bifrost v7 Panfrost 25.0.7 INT16=false; mediump rebaixa tcw/cw/colw/cw a f16, piora 165→171 inst/4,33 cyc e perde precisão de CC9/filtro 5 bits. highp obrigatório.")
    ov["R2-104"] = R("Hardware bilinear/bicubic (GL_LINEAR/VOP2 scaler) como filtro N64 é refutado: 23,90% componentes diferem (max 206; 128 vs 96), strip 92,95%, UV 5-bit 92,98%, mid 255 vs 191; kernel triangular ≠ bilinear. Manter NEAREST/filtro manual.")
    ov["R2-105"] = P("RGDS_P2_FILTER_BOUNDS=1 já é default e confirmado exato (prova de convexidade 0 fora de faixa; bounds mede 165 vs 168 inst — ruído); manter.", evidence="port/gfx_rgds_gles.h:60-62; port/rgds_shader_source.c:27; R2-TEX2-02", limitations="ganho marginal; remover bounds reintroduz clamp", activation="default (preexistente)", phase="NAO_SE_APLICA", impl="OK", integ="OK", comp="OK", tests="PARCIAL", equiv="PARCIAL", team="shaders", files="port/gfx_rgds_gles.h; port/rgds_shader_source.c")
    ov["R2-106"] = P("1×1/strip/coords/LOD/mip/paletas/dual-UV: bypasses 1×1/strip exatos e round-trip fp32 0 mismatch (1..512, REPEAT ±1000) já default; sem mip/LOD dinâmico, paleta/TMEM CPU/cache, uv_batches=0. Manter/confirmar, sem novo ganho.", evidence="port/gfx_rgds_gles.h; port/rgds_texture_resources.c; R2-TEX2-05/06", limitations="cobertura sintética; uv_batches=0 só em logs históricos", activation="default (preexistente)", phase="NAO_SE_APLICA", impl="OK", tests="PARCIAL", equiv="PARCIAL", team="shaders", files="port/gfx_rgds_gles.h; port/rgds_texture_resources.c; port/rgds_shader_source.c")
    ov["R2-107"] = R("Depth prepass / early_fragment_tests forçado / skip de clears / descarte de cor do jogo: prepass não garante depth de alpha/DEC/ordem, adiciona passe+store/load e viola fidelidade/NO-GO P2.5.6.")
    ov["R2-108"] = R("Occlusion queries/HZ/software occlusion/visibility buffer/deferred shading: Panfrost flush_writer+bo_wait/query BO por tile, HZ exigiria raster/readback, NO-GO atual sem contador F/prova.")
    ov["R2-109"] = R("Rejeição de degenerados/alpha-0 genérica sem prova: custo de tiler desprezível e risco de falso-negativo com arredondamento; prova existente cobre só rgds_alpha_proven_reject/alpha_pass.")
    ov["R2-110"] = R("Extensões GLES/PLS/framebuffer fetch/subpasses assumidas: extensão do aparelho não confirmada/não padrão; exigiria passe extra/ping-pong e não há evidência C6.")
    ov["R2-111"] = H("Reuso temporal entre poses diferentes é rejeitado; apenas poses com inputs byte-idênticos (câmera estática/menu/pausa) são condicional P3/P4, dependendo de fingerprint completo e decisão de contrato.", limitations="câmera móvel só 0,36% vértices invariantes; HUD 2D; reuso entre poses diferentes rejeitado", activation="não ativado (condicional P3/P4)")
    ov["R2-112"] = R("glFinish/glFlush/fences explícitas no hot path: swap já traz dependência implícita; fence/sync serializa CPU-GPU e não aumenta throughput; timer query por passe inválido; NO-GO explícito.")
    ov["R2-113"] = R("Fila >1 de flips/frames em voo; remover bp_wait_flips/wait do flip anterior: não aumenta throughput; sobe latência/memória (BO 6,29 MB) e risco de rasgo/frame incompleto; timeout/erros silenciosos; NO-GO.")
    ov["R2-114"] = R("frame_clock: aumentar cap swap_lead 4 ms ou reintroduzir catch-up/âncora de grade: cap deliberado; overrun sem catch-up evita teleporte/rajadas; deriva histórica é jitter/overrun; rejeitado.")
    ov["R2-115"] = R("PBO/glMapBufferRange/upload-readback assíncrono/fences: PBO/GLsync são core ES3.0 (correção), mas async/fence adiciona sync/fila sem gargalo medido; VBO ~0,4 MB/update; sync explícita NO-GO.")
    ov["R2-116"] = R("Work-conserving/predição conservadora/budget adaptativo como default: grade fixa cumpre 20 Hz/60 flips quando há capacidade; work-conserving pode enfileirar dois swaps no slot e bloquear; rejeitado como default (BUDGET=0).")
    ov["R2-117"] = R("KMS/mali rewrite; híbrido GLES+software como performance; renderer exclusivo; IR completa; pré-processamento amplo; inferência genérica de dependências; render graph runtime: rewrite não elimina fragmentos e é NO-GO/rejeitado (RED-01/03/05/07).")
    ov["R2-118"] = R("RGA/VPU/NPU; Vulkan/compute/SSBO/imagens como requisito: RGA desligado no kernel; RGA2 mainline sem seleção de interpolação; compute/SSBO não é fusão de tile; rejeitado como requisito.")
    ov["R2-119"] = R("Upgrade Mesa 25.0.7→26.x / Kraid / FAU constants Valhall / varyings refactor / CSF: G52 é Bifrost v7 (arch=7), Kraid só arch≥9; Mesa 26 exige clc/LLVM e não cobre G52; não é rota de ganho.")
    ov["R2-120"] = R("Renderers externos/portes de handheld (RT64/paraLLEl/GLideN64/libultraship/ROCKNIX/dArkOS/RK-CFW): incompatíveis por API/emulação/licença/arquitetura; libultraship outro pipeline já com backend; não adotar.")
    ov["R2-121"] = R("Metaprogramação/EqSat/Slang como runtime: driver já faz NIR/BIR; valor é gerar variantes exatas/provar equivalência offline (ferramenta de build/verificação), não runtime; rejeitado como runtime.")
    ov["R2-122"] = H("opcodes/correções Mesa ac23e3c6 (WaRaR pressure-schedule), 5fd3f274 (CSE ignore kill_ssa), 098b69a0 clean AFBC, 9fc555db clean tile, ff5e124f ETE etc.: condicionados a shaders reais >32 regs/padrões observados e upstream; sem evidência local.", limitations="34 shaders modelo 0 spills/32 regs; correções condicionais/upstream", team="profiles")
    ov["R2-123"] = R("OP-09/FID-16 opções B/D (PortZBuf_Read por frame/upper depth): B reintroduz ensure_canonical+capture_depth full 307.200 B+glReadPixels+stall e mata lazy canonical; D upper depth não equivale (contraexemplo de silhueta); rejeitar.")
    ov["R2-124"] = B("Rota 48k/EQ ou symmetric_rate forçados sem firmware: fora do repo, risco de mic/Bluetooth/timbre; Port3ds_AudioInit recusa taxa divergente (paridade 32 kHz); depende de BananaOS/ALSA.", evidence="Port3ds_AudioInit; OP-37; AUD-05", limitations="fora do processo; risco de áudio/timbre")
    ov["R2-125"] = R("CPU livre → passe de visibilidade/preparo na CPU para reduzir GPU: teto vertex/tiler histórico ≤6,7% (charged engine, não ALU); hardware já clipeia; culling adiciona estado/scissor/draws; não é alavanca.")
    ov["R2-126"] = R("Layout/memória/cache de dados como gargalo: BSS grande é lazy, VBO/record ~0,35–0,48 MB/update, memset scope 8 KB pequeno; mudar ABI quebra fixtures por ganho não provado; não é gargalo.")
    ov["R2-127"] = R("FID-16/pausa: corrigir glows/lens flare alterando fórmulas N64 ou cachear imagem de pausa: harness mostra glows verdadeiros em 752/32.768 cores (z=1.001), lens flare offscreen pelo sentinela 0xFFFC; alterar fórmulas/cachear imagem não é correção fiel; usar E/F/C.")
    ov["R2-128"] = R("MESA_SHADER_CACHE_DIR obrigatório/prewarm especulativo: run-port HOME=/data/home torna cache default-on; variável explícita é hardening opcional e prewarm especulativo vetado P2.8.6; não é requisito.")
    ov["R2-129"] = D("Reafirmação/consolidação de itens fora de meta (OP-24/44/45/46/47 etc.) já reconciliados na §3; sem entrega de código própria.")
    ov["R2-130"] = D("Reconciliação de OP-31/OP-42/OP-44/OP-45/OP-46/OP-47 etc. já coberta na §3 e nos itens R2 correspondentes; sem ação de código nova.")

    # ---------------- OP ----------------
    opmap = {
        "OP-01": ov["R2-001"], "OP-02": ov["R2-002"],
        "OP-03": P("Cache ranges de áudio está na dependência R2-077 (não implementado na baseline: refresh_ranges lê /proc/self/maps ~60×/s); paridade host no audit.", evidence="port/banana_game_loop.c:166-193; OP-03/R2-077", limitations="magnitude real do pump C6; otimização pendente", activation="prevista atrás de flag/fallback (runtime)", team="runtime"),
        "OP-04": P("Gate/amostragem de telemetria (measure_signal/note_geometry/REPLAY_GL/PROF_SET) está em R2-071/074; base mede signal ~1.594 frames/update; gate não implementado.", evidence="port/banana_audio.c; runtime_telemetry.c; R2-071", limitations="schema de logs exige flag; custo isolado não medido", activation="prevista atrás de flag", team="runtime"),
        "OP-05": P("Bufferizar stderr e gate de relatórios no cartão exFAT está junto de R2-071; stderr não bufferizado é fato, stall exFAT é hipótese; write() direto no crash handler deve ser mantido.", evidence="port/banana_main.c; runtime_telemetry.c; R2-071", limitations="stall exFAT C6; otimização pendente", activation="prevista atrás de flag", team="runtime"),
        "OP-06": P("Consolidar polls do owner e cachear stat('config') 20 Hz está em R2-072; stat 20 Hz preexiste, cache/coalescência não implementados; risco de lifecycle/input.", evidence="port/platform_ui.c; rgds_settings_store.c; R2-072", limitations="ganho CPU secundário; risco lifecycle/input", activation="prevista atrás de fixture/flag", team="runtime"),
        "OP-07": ov["R2-016"], "OP-08": ov["R2-015"], "OP-09": ov["R2-006"],
        "OP-10": ov["R2-051"],
        "OP-11": ov["R2-003"],
        "OP-12": P("bind_scoped + cache de unidade ativa já estão no exp@187bb92 (8b5af66/pre); backport ao main pendente; ganho de submissão CPU, não fill.", evidence="port/rgds_replay_state.c:24; gfx_rgds_gles.c; OP-12/R2-066", limitations="main carece de bind_scoped; ganho CPU submissão", activation="default na baseline exp; backport pendente", phase="AGUARDA_INTEGRACAO", tests="PARCIAL", team="runtime"),
        "OP-13": P("Remover checks/queries (glGetError ~6–7/frame, GetIntegerv por compose, PixelStorei por upload) e verify_state: verify_state já existe no exp; remoção exige flag de debug porque GetError é contrato de testes; pendente.", evidence="port/gfx_rgds_gles.c; rgds_compositor.c; rgds_texture_resources.c; OP-13", limitations="main sem verify_state robusto; GetError contrato de testes", activation="prevista atrás de flag debug", team="runtime"),
        "OP-14": H("Remover restaurações duplicadas de UseProgram/uniform pose/apply_depth/blend: condicionado a prova de contrato com draw()/estado externo (ADV-09) e A/B; '~15–25 chamadas/frame' é de fixture, não do aparelho.", limitations="No cross-owner GL cache; risco de contrato; sem A/B físico", team="shaders"),
        "OP-15": ov["R2-062"],
        "OP-16": ov["R2-075"],
        "OP-17": ov["R2-073"],
        "OP-18": ov["R2-074"],
        "OP-19": P("Higiene do emissor GLSL (helpers/uniformes condicionais, código morto, clamp redundante, dither uniforme): fonte -46,5% no experimento com SPIR-V main idêntico; ganho real só nos clamps (R2-035/036); higiene pendente e não vender como ganho.", evidence="port/rgds_shader_source.c; shader_source_parity.py; OP-19/R2-040", limitations="DCE do driver; higiene não é ganho de runtime; paridade byte-a-byte", activation="prevista com paridade (shaders)", team="shaders"),
        "OP-20": ov["R2-045"], "OP-21": ov["R2-052"], "OP-22": ov["R2-052"],
        "OP-23": ov["R2-055"],
        "OP-24": D("Alinhar default de resolução do exp (480×360) ao doc performance.md (320×240): decisão de produto/UX, não é FPS; lead/mantenedor decide sem alterar default nesta branch.", phase="AGUARDA_INTEGRACAO"),
        "OP-25": ov["R2-080"],
        "OP-26": T("Gate offline make test-fidelity é o entregável central desta equipe: tools/phase3/run_fidelity_gate.sh + alvos Makefile test-* + coverage checker. Ainda parcial enquanto fuzz/PCM/main×exp/donor não estão todos disponíveis.", evidence="logs/baseline-host-test.log; tools/phase3/run_fidelity_gate.sh; Makefile; reports/PHASE3_COVERAGE.md", limitations="donor/ROM/fuzz/áudio golden de outras equipes condicionais; gate registra SKIPs", commit=tooling_commit, activation="alvo make test-fidelity / run_fidelity_gate.sh", team="tooling"),
        "OP-27": ov["R2-019"],
        "OP-28": S("SUPERSEDED", "NAO_SE_APLICA", "Cache de shader em disco explícito/prewarm: run-port HOME=/data/home torna o cache Mesa default-on (ADV-06); MESA_SHADER_CACHE_DIR explícito é endurecimento opcional, não requisito; prewarm especulativo vetado P2.8.6.", activation="não ativado (cache default-on preexistente)", impl="N_A", integ="N_A", comp="N_A", tests="N_A", equiv="N_A", pack="N_A", phys="N_A", commit="-", evidence="run-port HOME=/data/home; PAN-07/08; ADV-06"),
        "OP-29": ov["R2-038"], "OP-30": ov["R2-042"], "OP-31": ov["R2-044"],
        "OP-32": H("Kernels ARMv6 do mixer (ADPCM SMLAD/envmix/mix gain/clamp) para NEON AArch64 com bit-exatidão: protótipos PASS nos 3 kernels no audit, mas A55 não medido e filtro/resample não prototipados; A/B depois de R2-071/077.", limitations="qemu não mede A55; hash PCM obrigatório", team="runtime"),
        "OP-33": H("Worker dedicado para o mixer (fila SPSC, ownership gAudioCtx/DMA/heap, suspend/resume, determinismo): só se após OP-03/04/32 o mixer puro dominar e houver núcleo livre; rompe single-owner; não escrever agora.", limitations="risco alto de áudio/saves/suspend; condicionado a perfil", team="runtime"),
        "OP-34": ov["R2-018"], "OP-35": ov["R2-095"], "OP-36": ov["R2-086"], "OP-37": ov["R2-081"], "OP-38": ov["R2-087"], "OP-39": ov["R2-085"],
        "OP-40": H("NEON/memoização no walk/escala (rgds_material_plan, decoders NEON): material ~29k tri/s tem custo pequeno, decoders só miss/load (hit 95–99%) e constantes D1 com prevalência desconhecida; condicionado a perfil A55/exatidão.", limitations="sem perfil A55; prevalência de constantes não medida", team="runtime"),
        "OP-41": ov["R2-097"], "OP-42": ov["R2-093"], "OP-43": ov["R2-096"], "OP-44": ov["R2-084"], "OP-45": ov["R2-113"], "OP-46": ov["R2-114"], "OP-47": ov["R2-115"],
    }
    ov.update(opmap)
    ov["OP-39"]["files"] = "tools/run-oot-banana.sh (repo); prep_ui.py; prep_storage.py"
    ov["R2-057"]["fidelity_risk"] = "censo de plan.kind/flags de blend; especialização fixed-function existente deve ser preservada"

    # ---------------- FID / EQ ----------------
    fidmap = {
        "FID-01": S("PARTIALLY_VERIFIED", "PENDENTE", "Lazy canonical funciona na baseline (depth_reads=0/materialized=0); z_kankyo/z_lights leem gZBuffer; falta confirmar cenas retail >320/logs hashes em campanha física.", activation="default (lazy canonical preexistente)", impl="OK", integ="OK", comp="OK", tests="PARCIAL", equiv="PARCIAL", pack="N_A", phys="PENDENTE", commit=BASE_COMMIT, evidence="port/frame_clock.c; gfx_rgds_gles.c; logs 7db4f8c (auditoria)", limitations="prova retail >320 depende de cenas/logs físicos", team="shaders"),
        "FID-02": H("capture_depth/D24 bias latente: não afeta gameplay atual, mas fixture Panfrost D24 sample/alias 0..0xFFFFFF + bias +1 Vs oráculo e teste de probe vs full (se FID-16 C) dependem do aparelho.", limitations="Panfrost D24 sample/alias físico não testado; não mudar bias global sem oráculo", team="shaders"),
        "FID-03": H("DEC approx D24 slope/dz sem Z18/DZ/coverage: oráculo RDP DEC + fixtures de intersecção/estrada/sombra/Lens e comparação A/B dependem de oráculo pinado e cenas reais.", limitations="sem oráculo RDP pinado/cenas reais; manter aproximação default documentada", team="shaders"),
        "FID-04": H("Culling e iluminação só pose canônica; vértices clippados por pesos: testes sintéticos de rotação rápida/poses afastadas/near/cloud/SKIP/wrap e A/B visual dependem de cenas/fixtures reais e não há oráculo N64 para poses intermediárias.", limitations="poses intermediárias são invenção do port; sem oráculo N64", team="shaders"),
        "FID-05": B("Decode CI main floor vs exp replicação diverge 1 LSB; falta definir oráculo único (Miyoo/RDP/ParaLLEl) com pin/licença registrada; teste exaustivo 0..31 sem tolerância 3 fica bloqueado pelo pin/licença.", evidence="FIDELITY_AND_EQUIVALENCE §3; EQ-03; RT-C-06", limitations="oráculo externo/licença ausente localmente", phase="PENDENTE"),
        "FID-06": H("Blender/coverage/memory-alpha aproximados; prim_dz morto; RGB555 pós-blend ausente: oráculo RDP independente para muxes suportados + expected_gap para memory-alpha/VISCVG/DZ/pós-blend; classificar uso real em traces; não implementar ping-pong/MRT sem A/B.", limitations="sem oráculo RDP/coverage real; memory-alpha/pós-blend fora do subset", team="shaders"),
        "FID-07": H("coverage32 single-sample; G_AC_DITHER Bayer fixo; coverage real ausente: fixtures GBI com G_AC_DITHER/PRNG/coverage-select + oráculo de coverage subpixel; não ativar MSAA/coverage FBO sem A/B.", limitations="coverage real fora do subset; sem oráculo subpixel", team="shaders"),
        "FID-08": S("PARTIALLY_VERIFIED", "PENDENTE", "CC9 exato no subset está implementado e verificado offline (prova exaustiva/alpha proof); noise/K4/K5/COMBINED anterior/LOD multi-nível fora do subset e sem oráculo; LOD força max/level0 testado.", activation="default (CC9 subset preexistente); variantes só com oráculo/censo", impl="OK", integ="OK", comp="OK", tests="PARCIAL", equiv="PARCIAL", pack="N_A", phys="HARDWARE", commit=BASE_COMMIT, evidence="port/rgds_shader_source.c; tests/material_key_fixture.c; FIDELITY_AND_EQUIVALENCE §3", limitations="gaps RDP fora do subset; sem oráculo independente para muxes noise/K4/K5", team="shaders"),
        "FID-09": S("PARTIALLY_VERIFIED", "PENDENTE", "TMEM shadow parcial implementado (layouts padrão/TLUT cobertos por fixtures sintéticas); TLUT/alias/feedback fora do subset e S2DEX scaling/ROI dependem de cenas/fixtures reais.", activation="default (shadow conservador preexistente)", impl="OK", integ="OK", comp="OK", tests="PARCIAL", equiv="PARCIAL", pack="N_A", phys="HARDWARE", commit=BASE_COMMIT, evidence="port/rgds_tmem.h; tests/tmem_fixture.c", limitations="layouts não padrão/TLUT/feedback/S2DEX sem oráculo real", team="shaders"),
        "FID-10": P("Z/w→[0,1], fog/clip F3DZEX2 sem near reject, G_BRANCH_Z/CULLDL por pose: fixtures sintéticas de near/eye/w≤0/fog saturação/guard-band/poses alternativas são offline, mas ainda não implementadas neste branch; não trocar política near.", evidence="port/rgds_clip.h; tests/pose_fixture.c; FIDELITY_AND_EQUIVALENCE §3", limitations="sem oráculo de microcódigo RSP pinado; cenas complexas/capturas", activation="prevista: fixtures/phase3 (shaders)", team="shaders"),
        "FID-11": H("Fixtures host provam subset; não cenas retail/Panfrost: matriz deve ser ampliada com fuzzing/diferencial/áudio e relatórios devem separar host/sintético de retail/device; depende de campanha física.", limitations="sem ROM/cenas reais/Panfrost no workspace", team="shaders"),
        "FID-12": P("Elisões/merges seguros no contrato e premissas sintáticas: implementação preexistente com prova conservadora; faltam testes de mutação do gerador (ordem de discard/derivadas/scissor/vp/preview/logo/KEEP) e viewport/scissor extremos.", evidence="port/rgds_alpha_proof.h; rgds_replay_record.c; tests/alpha_proof_fixture.c", limitations="mutação do gerador ainda não coberta; premissas sintáticas", activation="default (prova preexistente)", tests="PARCIAL", equiv="PARCIAL", team="shaders"),
        "FID-13": T("Gates P6/p110/parity/donor estavam fora do make test; Fase III cria make test-fidelity/run_fidelity_gate.sh + alvos test-* e coverage checker; ainda parcial (fuzz/áudio golden/donor condicionais).", evidence="tools/phase3/run_fidelity_gate.sh; Makefile targets; logs/baseline-host-test.log", limitations="gate registra SKIP para dependências ausentes (donor/ROM/fuzz); não masquerar regressão", commit=tooling_commit, activation="make test-fidelity / tools/phase3/run_fidelity_gate.sh"),
        "FID-14": H("Sem ROM/cenas reais/Panfrost/prevalência: oráculo CPU + DLs macro/fuzzing e campanha física futura com hashes/logs são necessários; não concluir fidelidade retail offline.", limitations="sem ROM/assets retais; campanha física futura", team="donor"),
        "FID-15": T("Gate único + fuzzing/property/differential/áudio/golden hashes: parte de gate/coverage entregue nesta fase (tools/phase3); fuzzing/áudio/hashes golden dependem de outras equipes e ainda não existem.", evidence="tools/phase3/run_fidelity_gate.sh; tools/check_phase3_coverage.py; Makefile", limitations="fuzz/property/differential/áudio golden pendentes; gate atual cobre make test/parity/probes/audits", commit=tooling_commit, activation="prevista: make test-fidelity/test-all", status="PARTIALLY_VERIFIED", phase="EM_ANDAMENTO"),
        "FID-16": H("gZBuffer stale/zero/5551 alimenta glows (752/32.768 cores) e pausa 5551; E (buffer de pausa 153.600 B) e F (bounds OOB) são determinísticos/baratos sem GPU/frame; C (probe pontual) experimental; B/D rejeitados. Implementação E/F e validação visual dependem de decisão/fixture/campanha física.", limitations="E/F não implementados na branch; C sem fixture GLES/física; gSunDL 4-bit não verificado; B/D rejeitados", team="donor"),
    }
    ov.update(fidmap)
    ov["FID-10"]["files"] = "port/rgds_clip.h; port/rgds_pose.h; tests/pose_fixture.c"
    ov["FID-12"]["files"] = "port/rgds_alpha_proof.h; port/rgds_replay_record.c; tests/alpha_proof_fixture.c"
    eqmap = {
        "EQ-01": S("PARTIALLY_VERIFIED", "PENDENTE", "Modelo point probe (D1 conversão D24→RGBA8 0 mismatches; custo D4) e counterexample upper existem no audit; probe GLES/1×1 vs capture_depth e validação física pendentes.", activation="experimental (não ativar por default)", impl="PARCIAL", integ="PENDENTE", comp="PENDENTE", tests="PARCIAL", equiv="PARCIAL", pack="N_A", phys="HARDWARE", commit=BASE_COMMIT, evidence="experiments/fidelity/depth_probe_model.py (auditoria); FID-16; EQ-01", limitations="sem fixture GLES/validação Panfrost; B/D rejeitados", team="shaders"),
        "EQ-02": P("Harness C standalone fid16_gzbuffer_harness.c existe na auditoria (C3/D1; boot 0/1001 glows; pós-captura 752/32768 para z=1.001; lens flare offscreen); incorporar ao gate e usar para travar regressões; E/F pendentes de implementação.", evidence="experiments/fidelity/fid16_gzbuffer_harness.c; fid16_harness_output.txt (auditoria)", limitations="não prova o que o jogador vê em cenas retail; harness fora do worktree", activation="prevista: fixture no make test-fidelity", team="shaders"),
        "EQ-03": B("Decode CI 5→8 bits diverge main×exp (floor vs replicação, 1 LSB); oráculo exaustivo 0..31 precisa de pin Miyoo/ParaLLEl/RDP e decisão de licença/proveniência.", evidence="EQ-03; FID-05; donor gfx_pc.c; expand_collision5", limitations="sem oráculo externo pinado/licença", phase="PENDENTE"),
        "EQ-04": H("Fixtures de clipping/culling/iluminação por pose (FID-04/FID-10) são sintéticas e offline, mas poses intermediárias não têm oráculo N64 e exigem A/B em cenas/campanha física.", limitations="sem oráculo N64 para poses intermediárias; P1.10.4 NOT RUN", team="shaders"),
        "EQ-05": T("Gate make test-fidelity é entregue em tools/phase3/run_fidelity_gate.sh + alvos Makefile; make test baseline preservado; ainda parcial para fuzz/PCM/main×exp/donor.", evidence="tools/phase3/run_fidelity_gate.sh; Makefile; logs/baseline-host-test.log", limitations="dependências ausentes registradas como SKIP; não afrouxar testes", commit=tooling_commit, activation="make test-fidelity / make test-all"),
        "EQ-06": P("Fuzzing GBI determinístico, property-based e golden hashes (FID-12/14): base de fixtures GBI/GLES/clock preexiste; harness de fuzz/hashes golden ainda não implementado.", evidence="tests/gles_fixture.c; tests/clock_fixture.c; donor_renderer_fixture.c; R2-005", limitations="sem seeds/hashes golden no worktree", activation="prevista: tests/phase3_*_fuzz* (equipe shaders/donor)", team="shaders"),
        "EQ-07": P("Matriz de precisão/ordem/transparência/depth/materiais e lacunas RDP: definições material/alpha/cc9 preexistem; gaps devem ser documentados como expected_gap e testados (FID-03/06/07/08/09), ainda pendente.", evidence="port/rgds_material.h; rgds_shader_source.c; rgds_draw_state.h; R2-009", limitations="gaps RDP sem oráculo independente; sem cenas retail", activation="prevista: matriz/fixtures (shaders)", team="shaders"),
        "EQ-08": S("PARTIALLY_VERIFIED", "PENDENTE", "Fixtures de áudio (pump clock, runtime audio, native-audio*) preexistem; governança de hash PCM bit-exato + protocolo de campanha física ainda não operacionalizada.", activation="prevista: gate de áudio (run_audio_gate.sh + hash PCM)", impl="PARCIAL", integ="PARCIAL", comp="OK", tests="PARCIAL", equiv="PARCIAL", pack="N_A", phys="HARDWARE", commit=BASE_COMMIT, evidence="port/runtime_audio.c; tests/audio_pump_clock_fixture.c; tests/runtime_audio_fixture.c; R2-010", limitations="sem hash PCM golden/campanha física; áudio bit-exato não provado em cenas", team="runtime"),
    }
    ov.update(eqmap)

    # ---------------- ADV ----------------
    for i in range(1, 12):
        aid = f"ADV-{i:02d}"
        if aid in ("ADV-04",):
            ov[aid] = P("main/v1.0.0 falham via run-port em 0.8.1 (marcador 2 linhas); exp@187bb92 tem as 3 proteções (PREEXISTING); backport/main e validação física pendentes.", evidence="port/platform_display.c:12-38; OP-01/R2-001; BANANAOS_LATEST_RESEARCH", limitations="main/v100 não corrigidos; validação física C6", activation="default na baseline exp; backport pendente", phase="AGUARDA_INTEGRACAO",
                         impl="PARCIAL", integ="PARCIAL", comp="OK", tests="PARCIAL", equiv="PARCIAL", team="lead")
        elif aid == "ADV-11":
            ov[aid] = B("Licença/proveniência subestimada (4 funções integrais do donor em exp 'not cleared'; LICENSE não amplo; arte/capturas; ROM-free ≠ licença): bloqueia release público até decisão G6.", evidence="LIC-01..08; SOURCE_AND_VERSION_INVENTORY §7; ADV-11", limitations="decisão humana/jurídica; não bloqueia pesquisa offline", activation="não ativado (release público bloqueado)", phase="PENDENTE")
        else:
            # Achados de auditoria confirmados/corrigidos: documentais, sem código próprio.
            ov[aid] = P("Achado adversarial confirmado/corrigido nos documentos da Fase 1/2; não é item de implementação próprio — a ação correspondente está nos R2/OP/FID mapeados no audit.", evidence="audits Fase 1/2 (ADVERSARIAL_REVIEW)", limitations="correção documental; ver itens de ação associados", activation="não se aplica (achado documental)", phase="NAO_SE_APLICA", impl="N_A", integ="N_A", comp="N_A", tests="PARCIAL", equiv="PARCIAL", team="lead")
            ov[aid]["status"] = "PREEXISTING"
            ov[aid]["commit"] = BASE_COMMIT

    # ---------------- RT ----------------
    for i in range(1, 14):
        rid = f"RT-I-{i:02d}"
        if rid in ("RT-I-10", "RT-I-11"):
            ov[rid] = H("Achado adversarial confirma ressalva C6 (memória 1 GB/MemTotal, KMS/fence/skew/térmica/3 poses não medidos/validados); exige campanha física, não é código offline.", limitations="sem medição física; não afirmar viabilidade/limites", team="lead" if rid == "RT-I-11" else "runtime")
        else:
            ov[rid] = P("Achado adversarial confirmado/corrigido nos documentos (matemática/contadores); correção documental preexistente, sem código próprio. A ação correspondente está no R2/OP/U2 citado.", evidence="ADVERSARIAL_REVIEW §3.1 (auditoria)", limitations="correção C4/C5/C3; não altera veredito; ver item de ação", activation="não se aplica (achado/medição)", phase="NAO_SE_APLICA", impl="N_A", integ="N_A", comp="N_A", tests="PARCIAL", equiv="PARCIAL", team="lead")
            ov[rid]["status"] = "PREEXISTING"; ov[rid]["commit"] = BASE_COMMIT
    for i in range(1, 13):
        pid = f"RT-P-{i:02d}"
        if pid == "RT-P-11":
            ov[pid] = R("Offload CPU/raster auxiliar/híbrido/GPU-driven: donor/software permanece só como oráculo/fallback raro; threads não aumentam throughput/fragmentos e não justificam rewrite.")
        elif pid == "RT-P-12":
            ov[pid] = R("Render 320×240 + upscale nearest para 1024 (e atalhos proibidos): mantido como NO-GO de fidelidade; 1024×768 é resolução semântica, não upscale do canônico.")
        else:
            ov[pid] = H("Proposta arquitetural condicionada (RT-P-00/ROADMAP M/N): KMS 1:1 + lower independente + 3 BOs + backend tile-minimal + variantes offline, com A/B físico obrigatório; não é ganho provado e não se soma.", limitations="FBO EGLImage/fence/atomic/input/pendente; ganho incerto C6/D6; não somar", activation="não ativado (opt-in/laboratório condicionado)", team="kms" if i in (1,2,3,4,9) else "shaders")
    for i in range(1, 28):
        cid = f"RT-C-{i:02d}"
        if cid in ("RT-C-01", "RT-C-03", "RT-C-04", "RT-C-11", "RT-C-12"):
            just = {
                "RT-C-01": "Alegativa de IR específica/render graph/backend Mali-only necessária: record selado já é IR; rewrite não remove fragmentos; rejeitado (RED-01/03/05).",
                "RT-C-03": "Alegativa de híbrido CPU/GPU/raster auxiliar/GPU-driven sem rewrite: software donor é oráculo; readback/stall quebra lazy; compute/SSBO não é fusão de tile; rejeitado.",
                "RT-C-04": "Alegativa de pipeline novo para 1024×768/3 poses: presets 1024 já existem e poses 1/2/3 no VS/replay e frame_clock; falta capacidade, não pipeline; rewrite rejeitado.",
                "RT-C-11": "Bilinear/bicubic hardware/VOP2 como filtro N64: 23,90% componentes diferem (max 206), strip 92,95%, UV 5-bit 92,98%, mid 255 vs 191; kernel triangular ≠ bilinear; refutado/NO-GO.",
                "RT-C-12": "BLEND-03 identidade/replace por alpha final 0/255 na forma atual: alpha é alterado após combiner (ALPHA_CVG_ONE/OPT_ALPHA/BLEND_*); forma atual rejeitada; reabrir só com prova do alpha final.",
            }[cid]
            ov[cid] = R(just)
        elif cid == "RT-C-02":
            ov[cid] = P("Alegativa de que KMS/DRM e lower independente exigem reescrever renderer/apresentação: refutada — platform_display é fronteira e lower reutiliza compositor; KMS é backend incremental condicional (R2-019/026).", evidence="port/platform_display.c; rgds_render_targets.c; DIRECT_SCANOUT_1024", limitations="KMS é pesquisa condicional; sem rewrite de renderer/GBI", activation="não ativado (KMS condicional R2-019)", phase="PENDENTE", impl="PARCIAL", tests="PARCIAL", equiv="PARCIAL", team="kms")
        elif cid == "RT-C-05":
            ov[cid] = P("Alegativa de que patch de driver é único caminho para invalidated: Mesa 25.0.7 re-adiciona resolve; glClear app-side é alternativa a testar em A/B (R2-016); patch invalidated é laboratório condicional (R2-068).", evidence="port/rgds_compositor.c:151-176; OP-07; R2-016/068", limitations="A/B físico pendente; patch de driver só laboratório/upstream", activation="não ativado (A/B pendente R2-016)", team="shaders")
        elif cid == "RT-C-06":
            ov[cid] = H("RGBA8UI/usampler2D como equivalente D1: existe em pan_format mas ausente em panfrost_afbc_format (perde AFBC); 3 legados normalizados diferem 1 ULP em 126/256; só protótipo opt-in P3 dual-format/A-B.", limitations="perde AFBC; conflita com texturas compartilhadas/upload; A/B físico necessário", team="shaders")
        elif cid == "RT-C-07":
            ov[cid] = P("Remover clamp do point sampler é exato sob RGBA8/NEAREST (floor x*255+0.5 mapeia byte em fp32; D1 spec + D2 host); clamp ainda presente na baseline; implementação é R2-035 (shaders).", evidence="port/rgds_shader_source.c:52-53; R2-035; RT-C-07", limitations="premissa RGBA8/NEAREST; assert/teste obrigatório; ganho ~1 ALU", activation="prevista atrás de variante (R2-035)", team="shaders")
        elif cid == "RT-C-08":
            ov[cid] = P("Remover clamp final CC9 é exato onde intervalo prova [0,255] em ambas as lanes, mas exige fixture w≤0/NaN e teste de mutação; clamp ainda presente; implementação é R2-036.", evidence="port/rgds_shader_source.c:190-195; rgds_cc9_analysis.h; R2-036", limitations="não cobre NaN/Inf com w=0/cw=0; condição no emissor", activation="prevista atrás de variante (R2-036)", team="shaders")
        elif cid == "RT-C-09":
            ov[cid] = H("Especialização compile-time de filtro é D1 por inlining exato, mas filtro é uniforme por textura/batch e não está na chave de 96 bits; exige censo real, cobrir strip/mid e A/B Mali.", limitations="filtro fora da chave; variantes aumentam compilações; sem censo", team="shaders")
        elif cid == "RT-C-10":
            ov[cid] = H("Bypass de textura constante é D1-domain se todos os texels RGBA8 decodificados forem iguais, mas exige detecção pós-decode (CI/TMEM) e invalidação em TexSubImage; prevalência desconhecida; P3.", limitations="prevalência desconhecida; invalidação/identidade de geração; A/B físico", team="shaders")
        elif cid == "RT-C-13":
            ov[cid] = P("Alpha-proof conservadora (4.734.976 casos, 0 unsound) e rgds_alpha_proof.h existem; manter e adicionar teste de mutação/fixture ALPHA_CVG_ONE/flags que alteram alpha final.", evidence="port/rgds_alpha_proof.h; tests/alpha_proof_fixture.c; FIDELITY_AND_EQUIVALENCE", limitations="premissas sintáticas; mutações do emissor devem desligar provas", activation="default (prova preexistente)", tests="PARCIAL", equiv="PARCIAL", team="shaders")
        elif cid == "RT-C-14":
            ov[cid] = H("Culling conservador pós-NDC/scissor (VIS-04): oráculo amostral 4000 trials/0 falsos negativos não cobre w≤0/NaN/bordas; exige prova analítica + teste exaustivo + censo do scissor efetivo; só pesquisa P3, não default.", limitations="amostral; não cobrir w≤0/NaN; não é default", activation="não ativado (pesquisa P3)", team="shaders")
        elif cid == "RT-C-15":
            ov[cid] = ov["R2-053"]
        elif cid == "RT-C-16":
            ov[cid] = ov["R2-016"]
        elif cid == "RT-C-17":
            ov[cid] = H("FID-16 probe pontual de depth: janela do record anterior disponível e D24→RGBA8 0 mismatches; depth-only com reject/DEC/textura/derivadas/scissor esparso é C6/D6 e PBO/GLsync core; probe experimental sem fixture Panfrost.", limitations="PBO/GLsync core (correção); probe sem fixture GLES/Panfrost; B/D rejeitados", team="shaders")
        elif cid == "RT-C-18":
            ov[cid] = H("KMS 1:1: REFLECT_Y não é obrigatório por prova; XRGB8888/ARGB8888/FBO EGLImage têm convenção de origem a validar contra SDL/captura e resetar no close — exige aparelho.", limitations="convenção de origem/alpha/rotação não validada fisicamente", team="kms")
        elif cid == "RT-C-19":
            ov[cid] = H("IN_FENCE_FD é requisito de robustez do desenho proposto, não obrigatório por evidência (SDL atual usa PAGE_FLIP legado sem fence); validar sob carga no kernel/aparelho.", limitations="requisito proposto, não fato medido; fallback glFinish sob carga a validar", team="kms")
        elif cid == "RT-C-20":
            ov[cid] = H("Lower dirty/event-driven é ganho de composição, não semântica: adicionar gate flip_top−flip_bottom em gameplay vs menu e validar pose congelada em dim/snapshot e frequência UI ≤20 Hz no aparelho.", limitations="skew/CRTCs independentes podem defasar UI↔topo; HUD/mapa mudam 20 Hz", team="kms")
        elif cid == "RT-C-21":
            ov[cid] = H("Reuso temporal: entre poses diferentes rejeitado (cada pose limpa cor+depth); apenas poses com inputs byte-idênticos (câmera parada 100% vs móvel 0,36%) são condicional P3/P4 com fingerprint completo e decisão de contrato.", limitations="não reusar entre poses diferentes; fingerprint/contrato ausente", activation="não ativado (condicional P3/P4)", team="shaders")
        elif cid == "RT-C-22":
            ov[cid] = P("Interpolação/3 poses e highp: mediump/FP16 refutado (171 vs 165 inst, perde tcw/colw/cw/CC9/filtro 5 bits); highp e 3 poses são obrigatórios e já preservados na baseline.", evidence="port/rgds_pose.h; port/rgds_shader_source.c; FIDELITY_CONTRACT; PHASE1 §3", limitations="mediump reprovado; 3 poses completas em 1024×60 nunca medidas (U2-19)", activation="default (highp/3 poses preexistentes)", phase="NAO_SE_APLICA", impl="OK", integ="OK", comp="OK", tests="PARCIAL", equiv="PARCIAL", team="shaders")
        elif cid == "RT-C-23":
            ov[cid] = H("Modelo de banda/passe não justifica decisão sem medição física: C/F/K_eff/taps/banda efetiva/clock/térmica não medidos; números são D4 condicionais (sem AFBC/CRC/cache/contenção); campanha necessária.", limitations="D4 não é FPS/medição; 4,93 GB/1,887 GB são modelo não comprimido", team="shaders")
        elif cid == "RT-C-24":
            ov[cid] = P("Filtro/1×1/constante: effective_filter já cobre 1×1 na baseline; bypass de constante é D1-domain pós-decode (não custo zero) e exige identidade/invalidação; documentar que efetive_filter é parte do descritor pinado.", evidence="port/gfx_rgds_gles.c:455-460; rgds_shader_source.c; OP-29/40", limitations="mudança de filtro deve entrar na chave; prevalência de constante desconhecida", activation="default 1×1 preexistente; constante condicional", team="shaders")
        elif cid == "RT-C-25":
            ov[cid] = H("FID-16 é real (glows variam 752/32.768 cores; lens flare offscreen pelo sentinela 0xFFFC; pós-pausa cor 5551 envenena gZBuffer); E (buffer pausa 153.600 B) e F (bounds) independentes de probe/PBO; C experimental; B/D rejeitados.", limitations="E/F não implementados; C sem fixture/Panfrost; gSunDL 4-bit não verificado", team="donor")
        elif cid == "RT-C-26":
            ov[cid] = P("Highp + experimentos host (SPIR-V/llvmpipe) são C3/D5–D7, não prova Mali-Bifrost v7 (RA 32 regs/FRCP/FROUND/message preload); rotular resultados offline como C3/C5 e exigir teste no device/compilador real.", evidence="PANFROST_COMPILER_AND_ISA; experiments/panfrost (auditoria); RT-C-26", limitations="llvmpipe usa NIR/LLVM x86; harness Bifrost é modelo offline", activation="não se aplica (classificação/rotulagem)", phase="NAO_SE_APLICA", impl="N_A", tests="PARCIAL", equiv="PARCIAL", team="shaders")
            ov[cid]["status"] = "PREEXISTING"; ov[cid]["commit"] = BASE_COMMIT
        elif cid == "RT-C-27":
            ov[cid] = P("Otimizações de CPU (NEON/áudio/vertex/estado) não são o caminho principal para 60 Hz: histórico 1024/60 tem 97,22% tempo cobrado em jobs de fragmento (~2,04 poses/update); CPU owner ~24–34 ms/50 ms e áudio ~20% são headroom/secundários.", evidence="HISTORICAL_CAUSAL_ANALYSIS; PHASE1_RECONCILIATION; RT-C-27", limitations="não somar ganho de CPU a fragmento; headroom secundário", activation="não se aplica (classificação/guarda)", phase="NAO_SE_APLICA", impl="N_A", tests="PARCIAL", equiv="PARCIAL", team="lead")
            ov[cid]["status"] = "PREEXISTING"; ov[cid]["commit"] = BASE_COMMIT

    # ---------------- LIC ----------------
    for i in range(1, 9):
        lid = f"LIC-{i:02d}"
        ov[lid] = B(f"Licença/proveniência LIC-{i:02d} permanece aberta; bloquear release público/redistribuição até decisão humana (G6). ROM-free ≠ licença; desenvolvimento interno/offline pode avançar com G0–G5.", evidence="SOURCE_AND_VERSION_INVENTORY §7; LICENSE; THIRD_PARTY_NOTICES; LIC-01..08", limitations="decisão humana/jurídica; não é parecer jurídico; ver fonte LIC", activation="não ativado (release público bloqueado)", phase="PENDENTE")

    # ---------------- U2 ----------------
    u2_override = {
        "U2-16": H("FID-16 real; efeito visual/glows/sol/pausa depende de cenas retail e probe experimental; E/F determinísticos offline pendentes de implementação; OOB bounds a corrigir.", limitations="sem cenas reais/Panfrost; gSunDL 4-bit não verificado; B/D rejeitados", team="donor"),
        "U2-17": H("Prevalência real de textura constante, alpha-pass, BLEND-03, clamps e filtros exige censo físico (RGDS_P2_MATERIAL_TRACE/P6_BATCH_CENSUS); provas offline não substituem prevalência.", limitations="censo desligado; examined_batches=0/uv_batches=0 históricos", team="shaders"),
        "U2-20": T("Gate de fidelidade + FID-01..15 + lacuna de ROM/capturas: gate/coverage entregues em tools/phase3 (parcial); fuzz/PCM/main×exp/donor e cenas retail ausentes.", evidence="tools/phase3/run_fidelity_gate.sh; tools/check_phase3_coverage.py; reports/PHASE3_COVERAGE.md", limitations="ROM/capturas retail ausentes (FID-14); fuzz/áudio/main×exp de outras equipes", commit=tooling_commit, activation="make test-fidelity / run_fidelity_gate.sh"),
        "U2-26": P("Convergência de base: exp@187bb92 tem proteções 0.8.x/c48ef23/bind_scoped; main/v100 não; patch VOP2 alignment não aplicado; decisão de base e backport dependem do lead (G0).", evidence="PHASE1_RECONCILIATION; BANANAOS_LATEST_RESEARCH; OP-01/02/12", limitations="main/v100 divergentes; firmware 0.8.2-rc2 não lançado", activation="default na baseline exp; backport pendente", phase="AGUARDA_INTEGRACAO", impl="PARCIAL", tests="PARCIAL", equiv="PARCIAL", team="lead"),
        "U2-27": B("Licença/proveniência LIC-01..08 e ROM-free ≠ licença: todos abertos; release público/redistribuição bloqueados até decisão humana (G6).", evidence="SOURCE_AND_VERSION_INVENTORY §7; LIC-01..08; ADV-11", limitations="decisão humana/jurídica; pesquisa offline permitida", activation="não ativado (release público bloqueado)", phase="PENDENTE"),
        "U2-28": B("Fidelidade retail: capturas/ROM ausentes no workspace (FID-14); fixtures host cobrem subset; revisão visual/cenas reais dependem de ROM/assets autorizados externos.", evidence="FIDELITY_AND_EQUIVALENCE §5; FID-14; P1.10.4 NOT RUN", limitations="sem ROM/assets retais/capturas; não concluir fidelidade retail offline", phase="PENDENTE"),
        "U2-33": R("RGA2/escalador de hardware/outras unidades do SoC: RGA desligado no kernel; RGA2 mainline sem seleção de interpolação; VOP2 scaler é bilinear/bicubic (não nearest) e VPU/NPU não resolvem raster; rejeitado como alavanca de fidelidade/performance."),
        "U2-34": R("Arquiteturas radicais/reescrita (visibility buffer, deferred, IR/render graph runtime, híbrido CPU, backend Mali-only, reescrita ampla): NO-GO/rejeitadas; não eliminam fragmentos e quebram fidelidade/ordem/ABI."),
        "U2-43": R("PBO async upload/orphan (OP-47): NO-GO atual; PBO/GLsync são core em ES3.0 (correção), mas async/fence adiciona sync/fila sem gargalo medido (VBO ~0,4 MB/update)."),
        "U2-44": R("Depth prepass/occlusion queries/HZ/MSAA/coverage real: NO-GO atual; prepass dobra geometria/raster/store/load e não garante equivalência; queries alteram ordem/semântica."),
        "U2-45": S("PARTIALLY_VERIFIED", "EM_ANDAMENTO", "Operacionalização do gate make test-fidelity/fuzzing/replay/áudio bit-exato/hashes golden: gate/coverage/Makefile targets entregues (parcial); fuzzing, PCM hash e golden de outras equipes ainda ausentes.", activation="make test-fidelity / test-all / run_fidelity_gate.sh", impl="PARCIAL", integ="PENDENTE", comp="OK", tests="PARCIAL", equiv="PARCIAL", pack="N_A", phys="N_A", commit=tooling_commit, evidence="tools/phase3/run_fidelity_gate.sh; tools/check_phase3_coverage.py; Makefile; logs/baseline-host-test.log", limitations="fuzz/PCM/golden/main×exp ainda não implementados; SKIPs explícitos", team="tooling"),
    }
    for i in range(1, 46):
        uid = f"U2-{i:02d}"
        if uid in u2_override:
            ov[uid] = u2_override[uid]
        else:
            # Default: incógnita física/empírica -> NEEDS_HARDWARE / PENDENTE.
            ov[uid] = H("Incógnita catalogada na Fase 2 permanece aberta; resolução exige campanha/medição física autorizada (C6) ou dado de censo; não há código offline que a feche sozinho.", limitations="hipótese/medição física pendente; não prometer números/FPS", activation="não ativado (campanha física futura)", team=None)

    # ---------------- G0..G7 ----------------
    gmap = {
        "G0": S("PARTIALLY_VERIFIED", "PENDENTE", "Compatibilidade/base: baseline exp@187bb92 tem COMPAT-01..03 e build AArch64 verificado; main/v100 sem backport; c48ef23/bind_scoped só no exp; gate G0 repetido em release continua parcial até convergência.", activation="baseline exp compatível; backport main pendente", impl="PARCIAL", integ="PARCIAL", comp="OK", tests="PARCIAL", equiv="PARCIAL", pack="PARCIAL", phys="HARDWARE", commit=BASE_COMMIT, evidence="logs/baseline-build.log; port/platform_display.c; OP-01/02/12; R2-001/002", limitations="main/v100 não corrigidos; validação física 0.8.x/0.6.0.1 pendente", team="lead"),
        "G1": T("Gate make test-fidelity: tools/phase3/run_fidelity_gate.sh + alvos Makefile + coverage entregues; parity/make test/probes p1/p110/audits rodam offline; donor/fuzz/PCM/golden condicionais ainda parciais.", evidence="tools/phase3/run_fidelity_gate.sh; Makefile; tools/check_phase3_coverage.py; reports/PHASE3_COVERAGE.md", limitations="gate registra SKIP para donor/ROM/fuzz/áudio; não cobre todas as fixtures P6 ainda", commit=tooling_commit, activation="make test-fidelity / make test-all"),
        "G2": P("Equivalência da mudança (D1/D2): base de fixtures/material key/alpha proof/GLES existe; provas/fixtures por mudança (shader/textura/replay/áudio) são responsabilidade de cada equipe e ainda pendentes.", evidence="tests/material_key_fixture.c; tests/alpha_proof_fixture.c; tests/gles_fixture.c; R2-035/036/038", limitations="D1/D2 por item ainda não documentada para todas as mudanças; fixtures novas ausentes", activation="prevista: por item (make test-shaders/test-replay/etc.)", tests="PENDENTE", equiv="PENDENTE", team="shaders"),
        "G3": P("Ordem/efeitos/determinismo: record/replay selado e testes de fixture existem; hash de sequência de draws/passes/clears/estado, pausa/preview/logo/transições e golden replay N vezes ainda pendentes.", evidence="port/rgds_replay_record.c; rgds_replay_state.c; tests/replay_*_fixture.c", limitations="sem hash de sequência/golden replay completo; mutações/preview/logo a cobrir", activation="prevista: fixture/golden hash (shaders/donor)", tests="PENDENTE", equiv="PARCIAL", team="shaders"),
        "G4": S("PARTIALLY_VERIFIED", "PENDENTE", "Áudio/threading/suspend: fixtures de áudio/pump clock/runtime audio e suspend existem e passam; hash PCM bit-exato, fila/token, suspend/resume/drops/underrun em campanha física ainda pendentes.", activation="prevista: gate de áudio + hash PCM", impl="PARCIAL", integ="PARCIAL", comp="OK", tests="PARCIAL", equiv="PARCIAL", pack="N_A", phys="HARDWARE", commit=BASE_COMMIT, evidence="tests/audio_pump_clock_fixture.c; tests/runtime_audio_fixture.c; tests/phase3_suspend_input_audio_fixture.c; R2-010", limitations="sem hash PCM golden/campanha física; underrun/suspend não medidos", team="runtime"),
        "G5": S("PARTIALLY_VERIFIED", "PENDENTE", "Build/estática/proibições: build AArch64 Bootlin ROM-free verificado na baseline (runtime 0ffc4f60…, link-report source_only_full_link_verified_unsealed); gates de grep/estática NO-GO e build experimental desta fase ainda pendentes.", activation="build reproduzível tools/phase3/build-*.sh; greps NO-GO pendentes", impl="PARCIAL", integ="PARCIAL", comp="OK", tests="PARCIAL", equiv="N_A", pack="PARCIAL", phys="N_A", commit=BASE_COMMIT, evidence="logs/baseline-build.log; reference/baseline-player/link-report.json; reports/BUILD_REPORT.md", limitations="sem build experimental/plan novo; sem grep gate automatizado de todas as proibições", team="tooling"),
        "G6": B("Licença/proveniência: LIC-01..08 abertos (LICENSE não ampla, 4 funções donor 'not cleared', arte/capturas, contratos privados/hashes retail, logs privados); decisão humana obrigatória antes de release público; ROM-free ≠ licença.", evidence="LIC-01..08; SOURCE_AND_VERSION_INVENTORY §7; ADV-11", limitations="decisão humana/jurídica G6; não bloqueia pesquisa offline", activation="não ativado (release público bloqueado)", phase="PENDENTE"),
        "G7": H("Decisão de promoção física: A/B pareado/matriz física futura autorizada (flips por CRTC, 3 poses/20 Hz, 2 telas, fidelidade, áudio/input/suspend, térmica); nada foi executado no aparelho.", limitations="sem flip/foto/hash/counters físicos; nenhum ganho/FPS provado", activation="não ativado (campanha física futura)"),
    }
    ov.update(gmap)

    return ov


def build_rows(sources, overrides):
    rows = []
    all_items = []
    all_items.extend(sources["r2"].items())
    all_items.extend(sources["op"].items())
    all_items.extend(sources["fid"].items())
    all_items.extend(sources["adv"].items())
    all_items.extend(sources["rt"].items())
    all_items.extend(sources["lic"].items())
    all_items.extend(sources["u2"].items())
    all_items.extend(sources["g"].items())
    all_items.extend(sources["eq"].items())
    # Ordenação por universo e ID
    order = {"R2": 0, "OP": 1, "FID": 2, "EQ": 3, "ADV": 4, "RT-I": 5, "RT-P": 6, "RT-C": 7, "LIC": 8, "U2": 9, "G": 10}
    all_items.sort(key=lambda kv: (order.get(kv[1]["universe"], 99), kv[0]))
    for iid, base in all_items:
        o = overrides.get(iid)
        if o is None:
            raise SystemExit(f"classificação ausente para {iid}")
        d = dict(base)
        d.update(o)
        # defaults
        if not d.get("team"):
            d["team"] = infer_team(d.get("desc", "") + " " + d.get("source_summary", ""))
        if not d.get("activation"):
            d["activation"] = "não ativado"
        # Justificativa deve ser sempre substantiva
        just = (d.get("just") or "").strip()
        if not just:
            just = clean(d.get("source_summary") or d.get("desc") or "-", 260)
        d["just"] = just
        if not d.get("limitations") or d.get("limitations") in ("-", "—", "–"):
            d["limitations"] = clean(d.get("source_summary") or d.get("desc"), 200)
        if not d.get("fidelity_risk") or d.get("fidelity_risk") in ("-", "—", "–"):
            d["fidelity_risk"] = "ver auditoria/contrato de fidelidade (FIDELITY_CONTRACT)"
        if not d.get("evidence"):
            d["evidence"] = "-"
        if not d.get("commit"):
            d["commit"] = "-"
        if not d.get("dep_text") or d.get("dep_text") in ("-", "—", "–"):
            d["dep_text"] = ("depende de decisão/insumo externo (ver justificativa)" if d.get("status") == "BLOCKED_EXTERNAL" else "sem dependência bloqueante identificada (auditoria)")
        if not d.get("files") or d.get("files") in ("-", "—", "–"):
            d["files"] = "ver evidência/auditoria (arquivos citados na fonte)" if d.get("status") == "PREEXISTING" else "-"
        row = [
            iid, d["universe"], clean(d.get("desc", ""), 260),
            norm_prio(d.get("priority", "P2"), "P2"),
            clean(d.get("dep_text", "-"), 170),
            clean(d.get("team", "tooling"), 60),
            clean(d.get("files", "-"), 200),
            d["status"], d["status_fase3"], d["commit"],
            clean(d.get("evidence", "-"), 220),
            clean(d.get("limitations", "-"), 220),
            clean(d.get("fidelity_risk", "-"), 170),
            clean(d.get("activation", "não ativado"), 170),
            clean(d.get("just", "-"), 300),
            d["impl"], d["integ"], d["comp"], d["tests"], d["equiv"], d["pack"], d["phys"],
        ]
        assert len(row) == len(HEADER), (iid, len(row))
        rows.append(row)
    return rows


def render(rows, meta):
    counts = Counter(r[7] for r in rows)
    phase_counts = Counter(r[8] for r in rows)
    uni_counts = Counter(r[1] for r in rows)
    out = []
    out.append("# IMPLEMENTATION_TRACKER — Fase III (OoT RGDS Plus)")
    out.append("")
    out.append("**Gerado:** 2026-12-25 (checkpoint inicial da equipe Tooling/Tracker/Build/Cobertura, branch `p3/tooling`, base `187bb92`).")
    out.append("")
    out.append("> **Nota de governança:** este tracker é o inventário exaustivo e auditável da Fase III. Os estados da coluna `status` pertencem ao contrato permitido (`PREEXISTING`, `IMPLEMENTED`, `IMPLEMENTED_EXPERIMENTAL`, `VERIFIED_OFFLINE`, `PARTIALLY_VERIFIED`, `NEEDS_HARDWARE`, `BLOCKED_EXTERNAL`, `REJECTED`, `SUPERSEDED`, `NOT_APPLICABLE`). A coluna `status_fase3` registra o andamento operacional desta fase (`PENDENTE`, `EM_ANDAMENTO`, `CONCLUIDO`, `AGUARDA_INTEGRACAO`, `NAO_SE_APLICA`) sem substituir o estado contratual. Itens ainda não implementados usam `status_fase3=PENDENTE` com justificativa explícita; `NEEDS_HARDWARE` é reservado a decisões/validações que realmente exigem aparelho/campanha física; `BLOCKED_EXTERNAL` a insumos/decisões externas (licença, oráculo, firmware/upstream); `REJECTED`/`SUPERSEDED`/`NOT_APPLICABLE`/`PREEXISTING` a decisões/refutações/estado já existente. **O lead fará a atualização final dos estados/commits/evidências após a integração das equipes.**")
    out.append(">")
    out.append("> Fontes: auditorias da Fase 2 (`PERFORMANCE_OPPORTUNITIES_R2.md`, `PHASE1_RECONCILIATION.md`, `FIDELITY_AND_EQUIVALENCE.md`, `ADVERSARIAL_REVIEW.md`, `KNOWN_UNKNOWNS.md`, `SOURCE_AND_VERSION_INVENTORY.md`, `IMPLEMENTATION_ROADMAP.md`) e Fase 1 (`ADVERSARIAL_REVIEW.md` para ADV-01..11). Colunas de implementação/integração/compilação/testes/equivalência/pacote/validação física usam `OK`, `PARCIAL`, `PENDENTE`, `NAO`, `N_A`, `EXPERIMENTAL`, `HARDWARE`.")
    out.append("")
    out.append("## Resumo")
    out.append("")
    out.append("| Universo | Itens | " + " | ".join(STATUS) + " |")
    out.append("|---|---:|" + "---:|" * len(STATUS))
    for uni in ["R2", "OP", "FID", "EQ", "ADV", "RT-I", "RT-P", "RT-C", "LIC", "U2", "G"]:
        sub = [r for r in rows if r[1] == uni]
        c = Counter(r[7] for r in sub)
        out.append(f"| {uni} | {len(sub)} | " + " | ".join(str(c.get(s, 0)) for s in STATUS) + " |")
    out.append(f"| **Total** | **{len(rows)}** | " + " | ".join(f"**{counts.get(s, 0)}**" for s in STATUS) + " |")
    out.append("")
    out.append("Contagens por `status_fase3`: " + ", ".join(f"`{k}`={v}" for k, v in sorted(phase_counts.items())) + ".")
    out.append("")
    out.append(f"Universos cobertos: R2-001..R2-130 ({uni_counts.get('R2', 0)}), OP-01..OP-47 ({uni_counts.get('OP', 0)}), FID-01..FID-16 ({uni_counts.get('FID', 0)}), EQ-01..EQ-08 ({uni_counts.get('EQ', 0)}), ADV-01..ADV-11 ({uni_counts.get('ADV', 0)}), RT-I-01..RT-I-13 ({uni_counts.get('RT-I', 0)}), RT-P-01..RT-P-12 ({uni_counts.get('RT-P', 0)}), RT-C-01..RT-C-27 ({uni_counts.get('RT-C', 0)}), LIC-01..LIC-08 ({uni_counts.get('LIC', 0)}), U2-01..U2-45 ({uni_counts.get('U2', 0)}), G0..G7 ({uni_counts.get('G', 0)}). Total **{len(rows)}**.")
    out.append("")
    out.append("Observações de escopo:")
    out.append("- `RT-P-00` é a síntese da arquitetura mais promissora (não é um dos 52 achados RT); aparece como referência em `RT-P-01..12` e em `DECISIONS.md`.")
    out.append("- `ADV-01..11` vêm da auditoria adversarial da Fase 1 (`ADVERSARIAL_REVIEW.md`); os demais vêm da Fase 2.")
    out.append("- `LIC-01..08` e `G6` bloqueiam somente release público; pesquisa/desenvolvimento offline seguem com gates G0–G5.")
    out.append("- Nenhum item refutado/NO-GO foi transformado em obrigação de código; `REJECTED` documenta a decisão e `status_fase3=NAO_SE_APLICA`.")
    out.append("")
    sections = [
        ("R2", "1. R2-001..R2-130 — Matriz consolidada de oportunidades (Fase 2)"),
        ("OP", "2. OP-01..OP-47 — Reconciliação da Fase 1"),
        ("FID", "3. FID-01..FID-16 — Lacunas de fidelidade/equivalência"),
        ("EQ", "4. EQ-01..EQ-08 — Achados de fidelidade/equivalência (Fase 2)"),
        ("ADV", "5. ADV-01..ADV-11 — Achados adversariais (Fase 1)"),
        ("RT-I", "6. RT-I-01..RT-I-13 — Impossibilidade física/metodologia (adversarial)"),
        ("RT-P", "7. RT-P-01..RT-P-12 — Arquitetura mais promissora (adversarial)"),
        ("RT-C", "8. RT-C-01..RT-C-27 — Incrementalidade/fidelidade/equivalência (adversarial)"),
        ("LIC", "9. LIC-01..LIC-08 — Licenciamento e proveniência"),
        ("U2", "10. U2-01..U2-45 — Incógnitas conhecidas"),
        ("G", "11. G0..G7 — Gates de decisão/promoção"),
    ]
    for uni, title in sections:
        out.append(f"## {title}")
        out.append("")
        out.append("| " + " | ".join(HEADER) + " |")
        out.append("|" + "---|" * len(HEADER))
        for r in rows:
            if r[1] == uni:
                out.append("| " + " | ".join(r) + " |")
        out.append("")
    out.append("## Notas de atualização final (lead)")
    out.append("")
    out.append("- Atualizar `status`, `status_fase3`, `Commit`, `Teste/evidência` e campos de componente após integração de cada worktree (`p3/donor`, `p3/kms`, `p3/profiles`, `p3/runtime`, `p3/shaders`, `p3/tooling`, `p3/docs`).")
    out.append("- Reexecutar `python3 tools/check_phase3_coverage.py` e anexar `reports/PHASE3_COVERAGE.md`, `reports/phase3_coverage.json`, `reports/phase3_coverage.csv`.")
    out.append("- Não remover IDs; se um item for substituído, usar `SUPERSEDED`/`REJECTED` com justificativa e referência ao substituto.")
    out.append("- Itens `IMPLEMENTED*`/`VERIFIED_OFFLINE` exigem commit e teste/evidência; experimentos exigem flag/ativação explícita; `NEEDS_HARDWARE` exige validação física descrita.")
    out.append("")
    return "\n".join(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--audit-dir", type=Path, default=Path("/home/luiz/dev/oot-rgds-audit-phase2-20261225/audit"))
    ap.add_argument("--phase1-audit-dir", type=Path, default=Path("/home/luiz/dev/oot-rgds-audit-20261225/audit"))
    ap.add_argument("--out", type=Path, default=ROOT / "IMPLEMENTATION_TRACKER.md")
    ap.add_argument("--tooling-commit", default=None, help="commit da entrega de tooling para itens EM_ANDAMENTO (default: git HEAD atual)")
    args = ap.parse_args()
    audit, p1 = args.audit_dir, args.phase1_audit_dir
    fid_items, eq_items = parse_fid(audit)
    sources = {
        "r2": parse_r2(audit), "op": parse_op(audit), "fid": fid_items, "eq": eq_items,
        "adv": parse_adv(p1), "rt": parse_rt(audit), "lic": parse_lic(audit),
        "u2": parse_u2(audit), "g": parse_g(audit),
    }
    for k, expected in [("r2", 130), ("op", 47), ("fid", 16), ("eq", 8), ("adv", 11), ("rt", 52), ("lic", 8), ("u2", 45), ("g", 8)]:
        if len(sources[k]) != expected:
            raise SystemExit(f"parser {k}: esperado {expected}, obtido {len(sources[k])}: {sorted(sources[k])[:5]}...")
    tooling_commit = args.tooling_commit
    if not tooling_commit:
        import subprocess
        try:
            tooling_commit = subprocess.check_output(["git", "-C", str(ROOT), "rev-parse", "HEAD"], text=True).strip()
        except Exception:
            tooling_commit = "-"
    overrides = classify({"tooling_commit": tooling_commit})
    rows = build_rows(sources, overrides)
    text = render(rows, {"tooling_commit": tooling_commit})
    args.out.write_text(text + "\n", encoding="utf-8")
    print(f"Tracker gerado: {args.out} ({len(rows)} itens)")


if __name__ == "__main__":
    main()
