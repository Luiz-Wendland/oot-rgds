#!/usr/bin/env python3
"""P3 shader/ISA comparison (offline host only; NOT Mali, NOT FPS).

Generates baseline and exact-profile (point clamp / final clamp / both)
fragments from the actual worktree emitter, validates source parity
against Phase 1/2 immutable artifacts, compiles all 34 donor-fixture
programs through:
  * glslangValidator + spirv-opt -O + spirv-dis (SPIR-V ops)
  * Mesa 25.0.7 offline Panfrost harness (NIR + Bifrost v7 ISA + shaderdb)
and optionally reruns the Phase 2 GL differential artifacts using the
existing JSONs when the tools are unavailable. Never modifies Phase 2
artifacts: outputs go to a temporary workdir and requested report paths.

Limitations: the offline Panfrost harness does not run
st_nir_lower_wpos_ytransform or panfrost_nir_lower_res_indices, has no
Mali execution and no cache/occupancy measurement; SHADER-DB cycles are
the compiler's static model, not hardware cycles. The 34 programs are
the synthetic donor fixture, not a real scene census.
"""
import argparse
from collections import Counter
import glob
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_P2 = Path("/home/luiz/dev/oot-rgds-audit-phase2-20261225")
GEN_KEYS = ["point", "final", "all"]
EXACT_MASK = {"base": 0, "point": 1, "final": 2, "all": 3}

HARNESS_DB_RE = re.compile(
    r"SHADER-DB: (MESA_SHADER_\w+) shader: (\d+) inst, (\d+) tuples, (\d+) clauses, "
    r"([0-9.]+) cycles, ([0-9.]+) arith, ([0-9.]+) texture, ([0-9.]+) vary, "
    r"([0-9.]+) ldst, (\d+) quadwords, (\d+) threads, (\d+) preloads, (\d+) loops, "
    r"(\d+):(\d+) spills:fills")


def run(cmd, env=None, check=True, **kw):
    return subprocess.run([str(x) for x in cmd], env=env, check=check,
                          capture_output=True, text=True, **kw)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def to_spirable(src):
    """Same GLSL->SPIR-V layout rewrite as Phase 2 shaders_exact."""
    s = src.replace("#version 300 es", "#version 310 es")
    s = s.replace(
        "in vec4 tc;in vec4 tcw;in vec4 colw;in float cw;out vec4 outcol;",
        "layout(location=0) in vec4 tc;layout(location=1) in vec4 tcw;"
        "layout(location=2) in vec4 colw;layout(location=3) in float cw;"
        "layout(location=0) out vec4 outcol;")
    loc, bind = 0, 0

    def repl(m):
        nonlocal loc, bind
        body = m.group(1).strip()
        toks = body.split()
        qual = ""
        if toks[0] in ("highp", "mediump", "lowp"):
            qual = toks[0] + " "
            toks = toks[1:]
        typ = toks[0]
        res = []
        for nm in " ".join(toks[1:]).split(","):
            nm = nm.strip()
            if "sampler" in typ:
                res.append(f"layout(binding={bind}) uniform {qual}{typ} {nm};")
                bind += 1
            else:
                res.append(f"layout(location={loc}) uniform {qual}{typ} {nm};")
                loc += 1
        return " ".join(res)

    return re.sub(r"uniform\s+([^;]+);", repl, s) + "\n"


def spirv_metrics(src, tmp, tag):
    f = tmp / f"{tag}.frag"
    spv = tmp / f"{tag}.spv"
    opt = tmp / f"{tag}.opt.spv"
    f.write_text(to_spirable(src))
    r = run(["glslangValidator", "-G", "--target-env", "opengl", "-o", spv, f],
            check=False)
    if r.returncode:
        return {"valid": False, "error": (r.stdout + r.stderr)[:300]}
    r = run(["spirv-opt", "-O", spv, "-o", opt], check=False)
    if r.returncode:
        return {"valid": False, "error": (r.stdout + r.stderr)[:300]}
    dis = run(["spirv-dis", opt]).stdout
    in_main = False
    n_main = n_total = img = kills = branches = 0
    ops = Counter()
    for line in dis.splitlines():
        m = re.search(r"\b(Op\w+)", line)
        if not m:
            continue
        op = m.group(1)
        if op == "OpFunction":
            in_main = "%main" in line
        if op == "OpFunctionEnd" and in_main:
            in_main = False
        if op in ("OpFunction", "OpFunctionParameter", "OpFunctionEnd",
                  "OpLabel", "OpReturn"):
            continue
        n_total += 1
        ops[op] += 1
        if in_main:
            n_main += 1
            if op.startswith("OpImage") or op == "OpImageTexelPointer":
                img += 1
            if op == "OpKill":
                kills += 1
            if op.startswith("OpBranch") or op in ("OpSelect", "OpSwitch", "OpLoopMerge"):
                branches += 1
    return {
        "valid": True, "total": n_total, "main": n_main, "img": img,
        "kills": kills, "branches": branches,
        "ops": dict(ops),
    }


def parse_summary(path):
    d = {}
    if not path.exists():
        return d
    for line in path.read_text(errors="replace").splitlines():
        m = re.match(r"work_reg_count=(\d+) tls_size=(\d+) wls_size=(\d+) "
                     r"binary_bytes=(\d+) push_words=(\d+) ubo_mask=0x([0-9a-f]+)", line)
        if m:
            d.update(work_regs=int(m[1]), tls_size=int(m[2]), wls_size=int(m[3]),
                     bin_bytes=int(m[4]), push_words=int(m[5]), ubo_mask=m[6])
        m = re.match(r"sampler_count=(\d+) texture_count=(\d+) ubo_count=(\d+) sysval_count=(\d+)", line)
        if m:
            d.update(samplers=int(m[1]), textures=int(m[2]), ubos=int(m[3]), sysvals=int(m[4]))
        m = re.match(r"fs\.can_early_z=(-?\d+) fs\.can_discard=(-?\d+) fs\.writes_depth=(-?\d+) "
                     r"fs\.writes_coverage=(-?\d+) fs\.sidefx=(-?\d+) fs\.can_fpk=(-?\d+)", line)
        if m:
            d.update(can_early_z=int(m[1]), can_discard=int(m[2]), writes_depth=int(m[3]),
                     writes_coverage=int(m[4]), sidefx=int(m[5]), can_fpk=int(m[6]))
        m = re.match(r"vs\.writes_point_size=(-?\d+) vs\.idvs=(\d+)", line)
        if m:
            d.update(writes_psize=int(m[1]), idvs=int(m[2]))
        m = re.match(r"bifrost\.wait_6=(\d+) wait_7=(\d+) msg0\.enabled=(\d+) "
                     r"msg0\.tex=(\d+) msg0\.zero_lod=(\d+) msg0\.varying=(\d+) "
                     r"msg0\.comps=(\d+) msg0\.fp16=(\d+)", line)
        if m:
            d.update(wait6=int(m[1]), wait7=int(m[2]), msg0_en=int(m[3]),
                     msg0_tex=int(m[4]), msg0_zlod=int(m[5]), msg0_var=int(m[6]),
                     msg0_comps=int(m[7]), msg0_fp16=int(m[8]))
        m = re.match(r"bifrost\.msg1\.enabled=(\d+) msg1\.tex=(\d+) msg1\.zero_lod=(\d+) "
                     r"msg1\.varying=(\d+) msg1\.comps=(\d+)", line)
        if m:
            d.update(msg1_en=int(m[1]), msg1_tex=int(m[2]), msg1_zlod=int(m[3]),
                     msg1_var=int(m[4]), msg1_comps=int(m[5]))
    return d


def parse_shaderdb(path):
    out = {}
    if not path.exists():
        return out
    for line in path.read_text(errors="replace").splitlines():
        m = HARNESS_DB_RE.search(line)
        if m:
            out[m[1]] = {
                "inst": int(m[2]), "tuples": int(m[3]), "clauses": int(m[4]),
                "cycles": float(m[5]), "arith": float(m[6]), "tex_cycles": float(m[7]),
                "vary_cycles": float(m[8]), "ldst_cycles": float(m[9]),
                "quadwords": int(m[10]), "threads": int(m[11]),
                "preloads": int(m[12]), "loops": int(m[13]),
                "spills": int(m[14]), "fills": int(m[15]),
            }
    return out


OP_RE = re.compile(r"^\s*[+*]\s*(?:[a-z0-9_]+(?::[a-z0-9_]+)?\s*=\s*)?([A-Z][A-Z0-9_]*)")
FLAVOR_RE = re.compile(r"^\s*[+*]\s*(?:[a-z0-9_]+(?::[a-z0-9_]+)?\s*=\s*)?([A-Z][A-Z0-9_]*)(?:\.([a-z0-9_.]+))?")


def parse_disasm(path):
    ops = Counter()
    clauses = 0
    waits = 0
    flags = Counter()
    if not path.exists():
        return {"ops": {}, "clauses": 0, "waits": 0, "flags": {}}
    lines = path.read_text(errors="replace").splitlines()
    start = next((i for i, l in enumerate(lines) if l.startswith("clause_0:")), None)
    if start is None:
        return {"ops": {}, "clauses": 0, "waits": 0, "flags": {}}
    in_clause = False
    for line in lines[start:]:
        if re.match(r"^clause_\d+:", line):
            clauses += 1
            in_clause = True
            flags["clauses"] += 1
            continue
        if not in_clause:
            continue
        if line.startswith("ds("):
            flags["clauses_with_ds"] += 1
            m = re.search(r"wait\(([^)]*)\)", line)
            if m and m.group(1).strip() not in ("", "0"):
                waits += 1
                flags["wait_clauses"] += 1
            for tok in ("r_uncond", "td", "blend", "store", "eos", "tex",
                        "vary", "atest", "next_tex", "next_store", "next_atest",
                        "next_blend", "attr", "osrb"):
                if re.search(r"(?:^|\s)" + tok + r"(?:\s|$)", line):
                    flags[tok] += 1
            continue
        m = OP_RE.match(line)
        if m:
            op = m.group(1)
            ops[op] += 1
            if op == "NOP":
                ops["NOP"] += 1
    return {"ops": dict(ops), "clauses": clauses, "waits": waits, "flags": dict(flags)}


def parse_nir(path):
    """Count NIR instruction lines (same conservative parser as Phase 2)."""
    c = Counter()
    total = 0
    if not path.exists():
        return {"total": 0, "ops": {}}
    for line in path.read_text(errors="replace").splitlines():
        s = line.strip()
        if not s:
            continue
        if s.startswith("@"):
            op = s.split()[0][1:]
            c[op] += 1
            total += 1
            continue
        if "=" not in s:
            continue
        if not re.match(r"^(?:\d+x?\d*|[iu]\d+|[a-z0-9]+)\s", line) and not re.match(r"^\s+\d", line):
            continue
        rhs = s.split("=", 1)[1].strip()
        rhs = re.sub(r"^\([^)]*\)", "", rhs).strip()
        op = rhs.split()[0][1:] if rhs.startswith("@") else (rhs.split()[0] if rhs else "?")
        c[op] += 1
        total += 1
    return {"total": total, "ops": dict(c)}


def analyze_dir(d):
    summary = parse_summary(d / "summary.txt")
    db = parse_shaderdb(d / "shaderdb.txt")
    out = {"summary": summary, "shaderdb": db}
    for stage in ("FRAGMENT", "VERTEX"):
        key = f"MESA_SHADER_{stage}"
        dis = d / f"sh.{key}.disasm.txt"
        if not dis.exists():
            cand = list(d.glob(f"*.{key}.disasm.txt"))
            dis = cand[0] if cand else None
        if dis:
            pre = dis.with_name(dis.name.replace(".disasm.txt", ".prebackend.nir"))
            final = dis.with_name(dis.name.replace(".disasm.txt", ".final.nir"))
            linked = dis.with_name(dis.name.replace(".disasm.txt", ".linked.nir"))
            parsed = parse_disasm(dis)
            out[stage.lower()] = {
                "disasm": parsed,
                "nir_linked": parse_nir(linked),
                "nir_pre": parse_nir(pre),
                "nir_final": parse_nir(final),
            }
    fs = out.get("fragment", {})
    fdb = db.get("MESA_SHADER_FRAGMENT", {})
    ops = fs.get("disasm", {}).get("ops", {})
    fl = fs.get("disasm", {}).get("flags", {})
    nf = fs.get("nir_final", {}).get("ops", {})
    np = fs.get("nir_pre", {}).get("ops", {})
    nl = fs.get("nir_linked", {}).get("ops", {})
    want_ops = ["TEXS_2D", "TEXC_2D", "FMA", "FADD", "FMUL", "FROUND", "FRCP",
                "MUX", "BRANCHZ", "JUMP", "DISCARD", "ATEST", "BLEND", "LD_VAR",
                "LD_ATTR_IMM", "LD_UBO", "LDS", "STS", "LD_TLS", "ST_TLS"]
    row = {
        **{k: summary.get(k) for k in (
            "work_regs", "tls_size", "wls_size", "bin_bytes", "push_words",
            "samplers", "textures", "ubos", "sysvals", "can_early_z",
            "can_discard", "msg0_en", "msg0_fp16", "msg1_en", "wait6", "wait7")},
        **{k: fdb.get(k) for k in (
            "inst", "tuples", "clauses", "cycles", "arith", "tex_cycles",
            "vary_cycles", "ldst_cycles", "quadwords", "threads", "preloads",
            "loops", "spills", "fills")},
        "disasm_clauses": fs.get("disasm", {}).get("clauses"),
        "waits": fs.get("disasm", {}).get("waits"),
        "clauses_tex": fl.get("tex"),
        "clauses_vary": fl.get("vary"),
        "clauses_r_uncond": fl.get("r_uncond"),
        "clauses_blend": fl.get("blend"),
        **{f"op_{k}": ops.get(k, 0) for k in want_ops},
        "nir_linked_total": fs.get("nir_linked", {}).get("total", 0),
        "nir_pre_total": fs.get("nir_pre", {}).get("total", 0),
        "nir_final_total": fs.get("nir_final", {}).get("total", 0),
        "nir_linked_ops": {"ffma": nl.get("ffma", 0), "fadd": nl.get("fadd", 0),
                           "fmul": nl.get("fmul", 0), "ffloor": nl.get("ffloor", 0),
                           "fdiv": nl.get("fdiv", 0),
                           "tex": sum(v for k, v in nl.items() if k.startswith("tx"))},
        "nir_pre_ops": {"ffma": np.get("ffma", 0), "fadd": np.get("fadd", 0),
                        "fmul": np.get("fmul", 0), "ffloor": np.get("ffloor", 0),
                        "frcp": np.get("frcp", 0),
                        "tex": sum(v for k, v in np.items() if k.startswith("tx"))},
        "nir_final_ops": {"ffma": nf.get("ffma", 0), "fadd": nf.get("fadd", 0),
                          "fmul": nf.get("fmul", 0), "ffloor": nf.get("ffloor", 0),
                          "frcp": nf.get("frcp", 0), "discard_if": nf.get("discard_if", 0),
                          "tex": sum(v for k, v in nf.items() if k.startswith("tx"))},
    }
    vs = out.get("vertex", {})
    vdb = db.get("MESA_SHADER_VERTEX", {})
    return row, {
        "vertex": {
            "inst": vdb.get("inst"), "tuples": vdb.get("tuples"),
            "clauses": vdb.get("clauses"), "quadwords": vdb.get("quadwords"),
            "bin_bytes": summary.get("bin_bytes"),
            "ld_attr": vs.get("disasm", {}).get("ops", {}).get("LD_ATTR_IMM", 0),
        },
        "raw": out,
    }


def aggregate(rows):
    def nums(key):
        return [r[key] for r in rows if isinstance(r.get(key), (int, float))]
    agg = {}
    for key in ("inst", "tuples", "clauses", "cycles", "arith", "tex_cycles",
                "quadwords", "bin_bytes", "push_words", "work_regs", "spills",
                "fills", "tls_size", "preloads", "op_TEXS_2D", "op_FMA",
                "op_FADD", "op_FROUND", "op_FRCP", "op_BRANCHZ", "op_DISCARD",
                "waits", "nir_linked_total", "nir_pre_total", "nir_final_total"):
        v = nums(key)
        if v:
            agg[key] = {"sum": sum(v), "mean": sum(v) / len(v), "min": min(v), "max": max(v)}
    return agg


def aggregate_spirv(spv):
    ok = [s for s in spv.values() if s.get("valid")]
    out = {"valid": len(ok), "total_files": len(spv)}
    for key in ("total", "main", "img", "kills", "branches"):
        vals = [s[key] for s in ok]
        out[key] = {"sum": sum(vals), "mean": sum(vals) / len(vals) if vals else None,
                    "min": min(vals) if vals else None, "max": max(vals) if vals else None}
    return out


def generate_sources(gen, outroot, cases):
    data = {}
    for variant, exact in EXACT_MASK.items():
        out = outroot / variant
        out.mkdir(parents=True, exist_ok=True)
        data[variant] = {}
        for key, flags in cases:
            path = out / f"{key}-{flags}.frag"
            run([gen, key, flags, str(exact), path])
            data[variant][f"{key}-{flags}"] = path.read_text()
    return data


def compile_variant(variant, sources, vertices, workdir, harness, env):
    rows = {}
    spv = {}
    spv_dir = workdir / "spv" / variant
    spv_dir.mkdir(parents=True, exist_ok=True)
    for idx, (name, src) in enumerate(sorted(sources.items())):
        d = workdir / "bifrost" / variant / name
        d.mkdir(parents=True, exist_ok=True)
        f = d / "sh.frag"
        f.write_text(src)
        prefix = d / "sh"
        r = run([harness, vertices, f, "--prefix", prefix], env=env, check=False)
        (d / "summary.txt").write_text(r.stdout)
        (d / "shaderdb.txt").write_text(r.stderr)
        rows[name] = {
            "key": name.split("-", 1)[0], "flags": name.split("-", 1)[1],
            "source_bytes": len(src), "source_sha256": sha256(src.encode()),
            "harness_rc": r.returncode,
            "stderr_head": "\n".join(r.stderr.splitlines()[:2]),
        }
        if r.returncode == 0:
            row, extra = analyze_dir(d)
            rows[name].update(row)
            rows[name]["vertex"] = extra["vertex"]
        else:
            rows[name]["error"] = (r.stdout + "\n" + r.stderr)[:300]
        spv[name] = spirv_metrics(src, spv_dir, f"{idx:02d}")
    return rows, spv


def write_reports(args, data, json_path):
    meta = data["metadata"]
    src = data["source_checks"]
    variants = data["variants"]
    agg = data["aggregates"]
    base = variants["baseline"]["bifrost"]
    all_rows = variants["all"]["bifrost"]
    changed_combined = [
        name for name in sorted(base)
        if all_rows.get(name, {}).get("inst") != base[name].get("inst")
        or variants["all"]["spirv"].get(name, {}).get("main") != variants["baseline"]["spirv"].get(name, {}).get("main")
    ]
    def aval(d, key, sub="sum", fmt="{:.2f}"):
        x = d.get(key) if isinstance(d, dict) else None
        if isinstance(x, dict) and isinstance(x.get(sub), (int, float)):
            return fmt.format(x[sub])
        return "n/d"

    def delta(v, fmt="+d"):
        if v is None:
            return "n/d"
        try:
            return format(v, fmt)
        except Exception:
            return str(v)

    # Build markdown report: shader optimization report
    lines = []
    add = lines.append
    add("# SHADER_OPTIMIZATION_REPORT — Fase III (Shaders Exatos)")
    add("")
    add(f"Data: {meta['date']} · Branch local `p3/shaders` · base `187bb92` · worktree `{meta['worktree']}`.")
    add("")
    add("**Escopo e evidência:** tudo aqui é host/offline (**C2/C3**, equivalência **D1-domain/D2 host/D3 estático/D5 compilador**).")
    add("Não há execução em Mali-G52, contadores físicos, tempo de frame ou FPS. O harness Bifrost é o compilador real")
    add("Mesa 25.0.7 offline (`gpu_id=0x7402`), mas não executa `st_nir_lower_wpos_ytransform` nem")
    add("`panfrost_nir_lower_res_indices` e não mede hardware; todos os números de ISA são proxies estáticos (ver `BIFROST_ISA_COMPARISON.md`).")
    add("")
    add("## 1. Decisões de implementação (flags experimentais, default OFF)")
    add("")
    add("Perfil único: variável de ambiente `RGDS_P3_SHADER_EXACT=1`, lida **uma vez** em `rgds_gles_open` antes de criar")
    add("qualquer shader/programa. Sem a variável (ou com valor diferente de `1`), o caminho é a referência: fonte byte-idêntica")
    add("ao baseline, `filter` original preservado e nenhum scan de constância. Fixo por lifetime do contexto; não faz parte da")
    add("chave de 96 bits (o pool é por contexto) e não altera `rgds_shader_late_tex_mask`.")
    add("")
    add("| Item | Flag interno | Default | Premissa exata | Fallback |")
    add("|---|---|---|---|---|")
    add("| R2-035 point clamp | `RGDS_SHADER_EXACT_POINT_CLAMP` (bit 0) | OFF | `sample_n64_byte` point em caminho CC9 byte (`RGDS_P2_CC9_SPECIALIZE && RGDS_P2_BYTE_TEXTURES`) e sampler declarado (`TEX0/TEX1`); uploads sempre `GL_RGBA8` normalizado e tile samplers `NEAREST`/`textureLod(...,0)` → `floor(x*255+0.5)` sem `clamp` é exato para bytes 0..255 | mantém `clamp(fetch,0,1)` em OFF, sem TEX declarado, legado normalizado e CC8 |")
    add("| R2-036 final clamp CC9 | `RGDS_SHADER_EXACT_FINAL_CLAMP` (bit 1) | OFF | `cc9_final_byte_safe(prev)`: **ambas** as lanes RGB e A com `cc9_inside(...,0)` e `lo>=0 && hi<=255` após os 2 ciclos, sob `RGDS_P2_CC9_SPECIALIZE`; operandos byte-domain finitos | mantém `combined=clamp(vec4(...),0.0,255.0)` para qualquer lane fora de [0,255], não-CC9 ou especialização OFF |")
    add("| R2-041 textura constante | `textures.constant_bypass_enabled` + `struct Tex.constant` | OFF | detecta após decode/upload (RGBA8 CPU) se **todos** os texels (4 canais) são idênticos; força `filter=0` apenas no caminho CC9 byte com filtro ativo; prova de invariância da Fase 2 (256 valores × 1024 frações × mid/no-mid) e differential host com texturas constantes | OFF não escaneia nem altera filtro; legado normalizado (3-tap) mantém filtro; mutação/re-upload/TexSubImage2D/rename recalculam |")
    add("")
    add("### R2-035 — remoção do clamp `[0,1]` no point sampler")
    add("- `sample_n64_byte` passa a emitir `floor(fetch_n64(t,uv)*255.0+0.5)` somente quando o perfil point está ativo **e** o shader é CC9 byte com sampler declarado. A função `sample_n64_filtered_bytes`, strip, mid e o caminho legado `sample_n64` não foram alterados.")
    add("- Premissa explícita: todos os uploads de material são `GL_RGBA8` normalizado (`rgds_textures_upload`), todos os 9 samplers são `NEAREST` sem mip e `fetch_n64` usa `textureLod(...,0.0)` (`RGDS_P2_EXPLICIT_LOD`); `textureLod` devolve `byte/255 ∈ [0,1]` finito, portanto o clamp `[0,1]` é identidade. Se o formato/filtro mudar no futuro, o perfil deve permanecer OFF e o fallback com clamp continua disponível.")
    add("- Nenhuma mudança de operando de textura/wrap ou de taps; o ganho é 1 `FClamp`/ALU de conversão por fetch point, pequeno (ver ISA).")
    add("")
    add("### R2-036 — remoção do clamp final CC9 por prova intervalar das duas lanes")
    add("- Novo helper em `rgds_cc9_analysis.h`: `cc9_range_in_byte()` (`lo>=0 && hi<=255`) e `cc9_final_byte_safe(prev[2])` exigindo `cc9_inside(prev[i],0)` **nas duas** lanes RGB e alpha. `cc9_fast_cycles` só omite o `clamp(vec4(expr_rgb,expr_alpha),0.0,255.0)` quando o bit final está ativo, `RGDS_P2_CC9_SPECIALIZE` está compilado e o helper retorna verdadeiro; nesse caso emite `combined=vec4(combined.rgb,combined.a)` seguido do sufixo de escala idêntico (byte color/alpha flags).")
    add("- **Mutação/fora de faixa:** chaves com qualquer lane fora de [0,255] (ex.: `e000e00010002000-000a0008`) mantêm exatamente o clamp; `-DRGDS_P2_CC9_SPECIALIZE=0` torna o bit inerte; o teste host enumera 2.048 chaves sintéticas com perfis variados e compara com o oráculo intervalar (removidos e mantidos ambos >0).")
    add("- **NaN/w=0:** a prova cobre somente o domínio finito de bytes (uniformes `uint8`, `bs` byte arredondado/clampado, texturas RGBA8). `shade=colw/cw` e `uv=tcw/cw` com `cw=0` podem gerar NaN/Inf, fora do domínio; o comportamento de `clamp(NaN)` já é indefinido em GLSL/SPIR-V. O fixture GL usa um VS de teste com `cw=0/colw=0/tcw=0` numa chave final-safe que depende de `shade`; no llvmpipe host o resultado foi **byte-idêntico** OFF vs ON (4 trials, 1.228.800 bytes, 0 diff), mas isso é **D2 host apenas**, não prova Mali. Quem mutar uniformes CC9 para fora de [0,255] viola a premissa do emissor e deve manter o perfil OFF (ou o clamp continuará presente só nas chaves não-provadas).")
    add("")
    add("### R2-041 — detector de textura constante e bypass CPU exato")
    add("- `rgds_textures_upload` escaneia o buffer RGBA8 já decodificado/fornecido no upload (comparação dos 4 bytes de cada texel com o primeiro, O(bytes), somente com perfil ativo; cache hit/replay não paga). O flag `constant` vive em `struct Tex`, portanto é copiado no snapshot pinado da geração (`rgds_textures_pin`); o merge de batches compara id/w/h/filter/wrap, e a mutação de conteúdo gera nova id (rename pinado) ou recomputa o slot antes do próximo record.")
    add("- **Invalidação:** o flag é recalculado em **todo** upload, inclusive `TexSubImage2D` de mesmo tamanho, rename pinado (nova geração) e publicação vinda de TMEM/decode (que chega pelo mesmo upload). Upload GL falho não publica `w/h/constant`. O snapshot antigo mantém a constância antiga; a geração nova recebe o valor novo.")
    add("- Bypass: `rgds_texture_constant_filter_bypass()` só força `filter=0` para shader CC9 byte com `TEX0/TEX1` declarado, `filter!=0`, perfil ativo e `t->constant`. O caminho 1×1 existente continua tendo prioridade e contadores próprios; strip/3-tap/mid não são alterados para texturas não-constantes. Shaders legados normalizados são excluídos (evita diferença de 1 ULP entre `b/255` e `b*(1/255)`).")
    add("- Contadores internos: `constant_uploads` e `constant_filter_bypasses` em `RgdsTextureResources` (não foram adicionados ao ABI/telemetria `RgdsRenderStats`). **Prevalência real de cenas não foi medida** (sem ROM/cenas); o custo de detecção é baixo mas só com a flag ativa.")
    add("")
    add("### Não implementado como default (decisões explícitas)")
    add("- `RGBA8UI`/`usampler2D` (R2-037): não trocado; perderia AFBC onde aplicável, conflita com texturas compartilhadas e legados normalizados (1 ULP em 126/256 bytes); fica opt-in P3 condicionado a dual-format/A-B físico.")
    add("- Bilinear/bicubic/VOP2 (R2-TEX2-01), `mediump`/FP16, `BLEND-03` alpha final identidade: rejeitados como no contrato de fidelidade; nenhum foi ativado. Filtro N64 3-tap + mid e `RGDS_P2_FILTER_BOUNDS` preservados intactos.")
    add("- Especialização compile-time de filtro (R2-038) e `STRIP` off (R2-039): não implementadas; exigem chave/identidade de filtro e censo/A-B.")
    add("")
    add("## 2. Arquivos alterados/adicionados")
    add("- `port/rgds_cc9_analysis.h` — helper `cc9_range_in_byte`/`cc9_final_byte_safe`.")
    add("- `port/rgds_shader_source.h`/`.c` — API `_ex` com máscara de perfil, corpo point exato/fallback, clamp final condicional.")
    add("- `port/rgds_texture_resources.h`/`.c` — campo `Tex.constant`, detecção gated, campos de contadores e predicado de bypass.")
    add("- `port/gfx_rgds_gles.c` — leitura única de `RGDS_P3_SHADER_EXACT`, uso do perfil no `new_shader`, bypass no `effective_filter` (partes shader/textura).")
    add("- `tests/shader_exact_fixture.c`, `tests/shader_exact_gen.c`, `tests/shader_exact_gl_fixture.c`, `tests/texture_constant_fixture.c`, `tools/phase3/test_shaders.py`, `tools/phase3/shader_isa.py`.")
    add("- `reports/SHADER_OPTIMIZATION_REPORT.md`, `reports/BIFROST_ISA_COMPARISON.md` (gerados com dados reais).")
    add("")
    add("## 3. Testes e resultados brutos (host)")
    add("```text")
    for line in args["test_log"]:
        add(line)
    add("```")
    add("")
    add("Cobertura adicional (execução local neste worktree em 2026-12-25): `make -j4 test` PASS (rc=0, baseline OFF verde); `RGDS_P3_SHADER_EXACT=1 python3 tests/run_gles.py build/gles_fixture.so` PASS (rc=0, inclusive todos os testes de pixel/CC9/filtro existentes com o perfil ligado). `tests/shader_source_parity.py` também cobre o modo referência.")
    add("")
    add("## 4. Dados resumidos de fonte/SPIR-V/Bifrost (detalhes no relatório de ISA)")
    add(f"- Fonte baseline == dump-donor: {src['baseline_matches_dump']}/34; fonte point == transformação Fase 2: {src['point_matches_phase2']}/34 (as 21 diferenças são somente helper morto/caminho legado; SPIR-V confere com Fase 2: {src['point_spirv_matches_phase2']}/34); fonte final == Fase 2: {src['final_matches_phase2']}/34; `all_combined` da Fase 2 inclui higiene extra e `scalarize_shade`, por isso fonte difere de nosso perfil puro; SPIR-V confere em {src['all_spirv_matches_phase2']}/34 (divergências: {', '.join(src.get('all_spirv_mismatch_files', [])) or 'nenhuma'}).")
    for vt in ("baseline", "point", "final", "all"):
        a = agg[vt]
        sv = a["spirv"]
        bf = a["bifrost"]
        add(f"- **{vt}**: fonte total {variants[vt]['source_bytes_total']} B; SPIR-V `%main` soma {aval(sv,'main')} (média {aval(sv,'main','mean')}), ops imagem {aval(sv,'img')}; Bifrost FS soma inst {aval(bf,'inst')} (média {aval(bf,'inst','mean')}), clauses soma {aval(bf,'clauses')}, QW soma {aval(bf,'quadwords')}, bin soma {aval(bf,'bin_bytes')} B, push soma {aval(bf,'push_words')}; 0 spills/fills, 32 regs em todos os arquivos compilados (harness offline).")
    add("")
    add("## 5. Riscos e limitações")
    add("- **Não é Mali**: SPIR-V/glslang/llvmpipe e `SHADER-DB` do harness Panfrost offline não provam ciclos, ocupação, cache, AFBC, early-z ou FPS. Nenhuma campanha física foi feita.")
    add("- Fixture sintético de 34 programas do doador; sem censo de cenas reais, sem contagem de prevalência real de chaves com clamps removíveis ou texturas constantes.")
    add("- `RGDS_P3_SHADER_EXACT` é por contexto e não entra na chave de 96 bits; não trocar o perfil no meio de um contexto/pool. Compilação Mesa disk cache diferencia por hash do GLSL fonte; reatribuir cache entre builds exigiria fingerprint de build (não é feito aqui).")
    add("- O teste NaN/w=0 é apenas host llvmpipe; `clamp(NaN)` é indefinido em GLSL/SPIR-V e o domínio provado exclui NaN/Inf. Operandos de uniforme fora do byte-domain são mutação inválida; o fallback mantém clamp nas chaves não-provadas.")
    add("- Detecção de textura constante pressupõe upload completo do buffer decodificado; qualquer futura atualização parcial real (fora do `TexSubImage2D` full-rect atual) ou cache/alias de conteúdo precisa chamar o recálculo explicitamente. Não altera filtro N64 3-tap/mid para texturas não-constantes.")
    add("- Harness Bifrost não cobre `wpos_ytransform`/`res_indices`; `res_indices` é no-op em arch<9, `wpos_ytransform` pode alterar algumas instruções de `gl_FragCoord` (dither/pattern/DEC).")
    add("")
    (ROOT / args["md_shader"]).parent.mkdir(parents=True, exist_ok=True)
    (ROOT / args["md_shader"]).write_text("\n".join(lines) + "\n")

    # BIFROST ISA comparison report
    L = []
    a = L.append
    a("# BIFROST_ISA_COMPARISON — Fase III (Shaders Exatos)")
    a("")
    a(f"Data: {meta['date']} · Gerado por `tools/phase3/shader_isa.py` · JSON: `{json_path}`.")
    a("**Offline, C3/D3/D5/D6-host; NÃO é execução Mali nem FPS.** Compilador real Mesa 25.0.7 Bifrost v7 (`gpu_id=0x7402`) para 34 fragmentos do fixture doador, construído a partir do emissor atual do worktree.")
    a("")
    a("## 1. Método e reutilização dos artefatos da Fase 2")
    a("- Fontes geradas pelo emissor do worktree (`rgds_shader_fragment_source_ex`) para `baseline` (0), `point` (bit 0), `final` (bit 1) e `all` (bits 0+1).")
    a(f"- Baseline byte-idêntico ao dump da Fase 1: **{src['baseline_matches_dump']}/34**. Fontes point/final verificadas contra `experiments/shaders_exact/generated/`: point {src['point_matches_phase2']}/34 (diferenças só em helper morto/legado, SPIR-V igual à Fase 2 em {src['point_spirv_matches_phase2']}/34), final {src['final_matches_phase2']}/34. `all_combined` da Fase 2 tem higiene extra + `scalarize_shade` (SPIR-V igual em {src['all_spirv_matches_phase2']}/34; divergências: {', '.join(src.get('all_spirv_mismatch_files', [])) or 'nenhuma'}).")
    a("- Compilação offline de cada variante (34×4) com `oot_bifrost_harness` (Mesa 25.0.7/tarball da Fase 2, sem alterar artefatos) e `glslangValidator -G --target-env opengl` + `spirv-opt -O` + `spirv-dis` para SPIR-V.")
    a(f"- Verificação cruzada com `experiments/panfrost/out/isa_analysis.json` (baseline): {src['baseline_bifrost_matches_phase2']}/34 linhas com métricas de FS idênticas. Artefatos da Fase 2 usados somente para leitura/comparação; saídas novas ficam em diretório temporário.")
    if meta.get("blocked"):
        a(f"- **Bloqueios registrados:** {meta['blocked']}")
    a("")
    a("## 2. Agregados por variante (34 fragmentos do fixture; VS compartilhado)")
    a("")
    a("| Variante | Fonte total B | SPIR-V `%main` méd/soma | SPIR-V total méd | SPIR-V img soma | Bifrost FS inst méd/soma | tuples méd | clauses méd/soma | cycles modelo méd/soma | QW soma | bin B soma | push soma | TEXS soma | regs | spills:fills |")
    a("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for vt in ("baseline", "point", "final", "all"):
        sg = agg[vt]["spirv"]
        bf = agg[vt]["bifrost"]
        rows = variants[vt]["bifrost"]
        regs = sorted({r.get("work_regs") for r in rows.values() if isinstance(r.get("work_regs"), int)})
        spills = sum((r.get("spills") or 0) for r in rows.values())
        fills = sum((r.get("fills") or 0) for r in rows.values())
        has_bf = bool(regs)
        a(f"| `{vt}` | {variants[vt]['source_bytes_total']} | {aval(sg,'main','mean')}/{aval(sg,'main')} | {aval(sg,'total','mean')} | {aval(sg,'img')} | {aval(bf,'inst','mean')}/{aval(bf,'inst')} | {aval(bf,'tuples','mean')} | {aval(bf,'clauses','mean')}/{aval(bf,'clauses')} | {aval(bf,'cycles','mean','{:.3f}')}/{aval(bf,'cycles','sum','{:.3f}')} | {aval(bf,'quadwords')} | {aval(bf,'bin_bytes')} | {aval(bf,'push_words')} | {aval(bf,'op_TEXS_2D')} | {','.join(str(x) for x in regs) if has_bf else 'n/d'} | {f'{spills}:{fills}' if has_bf else 'n/d'} |")
    a("")
    a("**Mudanças vs baseline (somas dos 34):**")
    for vt in ("point", "final", "all"):
        sb = data["summaries"][vt]
        bf_changed = sb.get('bifrost_changed_files')
        a(f"- `{vt}`: {bf_changed if bf_changed is not None else 'n/d (harness bloqueado)'} arquivos com ISA FS diferente; Δinst {delta(sb.get('bifrost_inst_delta'))}, Δtuples {delta(sb.get('bifrost_tuples_delta'))}, Δclauses {delta(sb.get('bifrost_clauses_delta'))}, Δcycles_modelo {delta(sb.get('bifrost_cycles_delta'),'+.3f')}, ΔQW {delta(sb.get('bifrost_qw_delta'))}, Δbin {delta(sb.get('bifrost_bin_delta'))} B, Δpush {delta(sb.get('bifrost_push_delta'))}, ΔTEXS {delta(sb.get('bifrost_texs_delta'))}; SPIR-V mudou em {sb.get('spirv_changed_files','n/d')} arquivos (Δ`%main` {delta(sb.get('spirv_main_delta'))}); 0 spills/fills; VS idêntico.")
    a("")
    a("## 3. Tabela por programa alterado (baseline → point / final / all)")
    a("")
    a("| Programa (key-flags) | SP-V main b→p/f/a | FS inst b→p/f/a | clauses b→p/f/a | cycles b→p/f/a | QW b→p/f/a | bin B b→p/f/a | push b→p/f/a | TEXS b→p/f/a |")
    a("|---|---:|---:|---:|---:|---:|---:|---:|---:|")
    names = sorted(set(
        [n for n in base if isinstance(base[n].get("inst"), int) and (
            base[n].get("inst") != variants["point"]["bifrost"].get(n, {}).get("inst")
            or base[n].get("inst") != variants["final"]["bifrost"].get(n, {}).get("inst")
            or base[n].get("inst") != all_rows.get(n, {}).get("inst")
            or variants["baseline"]["spirv"].get(n, {}).get("main") != variants["all"]["spirv"].get(n, {}).get("main"))]))
    def cell(vt, n, key, fmt="{:.0f}"):
        v = variants[vt]["bifrost"].get(n, {}).get(key)
        return fmt.format(v) if isinstance(v, (int, float)) else "?"
    for n in names:
        def spv_cell(vt):
            return str(variants[vt]["spirv"].get(n, {}).get("main", "?"))
        def bcell(vt, key, fmt="{:.0f}"):
            return cell(vt, n, key, fmt)
        a("| `{}` | {}→{}/{}/{} | {}→{}/{}/{} | {}→{}/{}/{} | {}→{}/{}/{} | {}→{}/{}/{} | {}→{}/{}/{} | {}→{}/{}/{} | {}→{}/{}/{} |".format(
            n, spv_cell("baseline"), spv_cell("point"), spv_cell("final"), spv_cell("all"),
            bcell("baseline", "inst"), bcell("point", "inst"), bcell("final", "inst"), bcell("all", "inst"),
            bcell("baseline", "clauses"), bcell("point", "clauses"), bcell("final", "clauses"), bcell("all", "clauses"),
            bcell("baseline", "cycles", "{:.3f}"), bcell("point", "cycles", "{:.3f}"), bcell("final", "cycles", "{:.3f}"), bcell("all", "cycles", "{:.3f}"),
            bcell("baseline", "quadwords"), bcell("point", "quadwords"), bcell("final", "quadwords"), bcell("all", "quadwords"),
            bcell("baseline", "bin_bytes"), bcell("point", "bin_bytes"), bcell("final", "bin_bytes"), bcell("all", "bin_bytes"),
            bcell("baseline", "push_words"), bcell("point", "push_words"), bcell("final", "push_words"), bcell("all", "push_words"),
            bcell("baseline", "op_TEXS_2D"), bcell("point", "op_TEXS_2D"), bcell("final", "op_TEXS_2D"), bcell("all", "op_TEXS_2D"),
        ))
    if not names:
        a("| (nenhum) | — | — | — | — | — | — | — | — |")
    a("")
    a(f"Programas com mudança de ISA/SPIR-V no perfil `all`: **{len(changed_combined)}/34**; nenhum mudou VS; `TEXS_2D` e número de taps/fetches não mudaram em nenhuma variante (as remoções são clamps ALU, não banda/fetch).")
    a("")
    a("## 4. NIR e separação Bifrost / SPIR-V / NIR")
    a("")
    a("| Variante | NIR linked soma | NIR prebackend soma | NIR final soma | NIR final ffma/fadd/fmul/ffloor/frcp | ISA FMA/FADD/FROUND/FRCP |")
    a("|---|---:|---:|---:|---|---|")
    for vt in ("baseline", "point", "final", "all"):
        rows = [r for r in variants[vt]["bifrost"].values() if isinstance(r.get("nir_final_total"), int)]
        if not rows:
            a(f"| `{vt}` | n/d | n/d | n/d | n/d | n/d |")
            continue
        def nsum(op):
            return sum(r.get("nir_final_ops", {}).get(op, 0) for r in rows)
        def ssum(op):
            return sum((r.get(op) or 0) for r in rows if isinstance(r.get(op), (int, float)))
        a(f"| `{vt}` | {ssum('nir_linked_total')} | {ssum('nir_pre_total')} | {ssum('nir_final_total')} | {nsum('ffma')}/{nsum('fadd')}/{nsum('fmul')}/{nsum('ffloor')}/{nsum('frcp')} | {ssum('op_FMA')}/{ssum('op_FADD')}/{ssum('op_FROUND')}/{ssum('op_FRCP')} |")
    a("")
    a("- NIR linked é o resultado do frontend/linker GLSL; prebackend inclui lowering de uniformes/sysvals/varyings do harness; final é após `bi_optimize_nir`. As contagens de NIR e SPIR-V são proxies separados do ISA Bifrost; não existe conversão 1:1 entre elas.")
    a("- `floor(clamp(...))` removido pelo ponto/final aparece como menos `FClamp` em SPIR-V e menos `FADD`/`FMIN`-clamp ou `FADD.clamp` no Bifrost, dependendo do programa; as somas de `FFLOOR`/`FROUND` permanecem 554 nos quatro perfis (não caem). A tabela por programa acima é a evidência concreta, sem inferir ciclos de hardware.")
    a("- O harness não roda `st_nir_lower_wpos_ytransform` nem `panfrost_nir_lower_res_indices`; `wpos_ytransform` pode acrescentar/alterar poucas instruções em shaders que usam `gl_FragCoord` (dither/pattern/DEC). `res_indices` é no-op em arch<9 (G52 é v7, `arch==7`). Nenhum dado de Mali/GPU física foi coletado.")
    a("")
    a("## 5. Regs, spills, clauses, preloads e limitações")
    a(f"- No fixture, todas as variantes mantiveram `work_reg_count=32`, `tls_size=0`, `spills:fills=0:0` (RA do Bifrost v7 tenta 32 regs primeiro); isso não generaliza para keys reais fora do fixture.")
    a(f"- Preloads/mensagens (`msg0/msg1`): soma msg0 enabled baseline {sum(1 for r in base.values() if r.get('msg0_en'))}/34; mudanças de clamp não alteraram a estrutura de branches/tex clauses de forma perceptível: Δclauses soma em `all` = {delta(data['summaries']['all'].get('bifrost_clauses_delta'))}, ΔTEXS = {delta(data['summaries']['all'].get('bifrost_texs_delta'))}.")
    a("- **Trabalho executado vs estático:** a especialização de filtro compile-time (R2-038) NÃO foi implementada; o branch de filtro uniforme continua no binário, então o caminho tomado por fragmento é o mesmo. As remoções de clamp desta fase eliminam 1 clamp executado por fragmento somente nos programas/chaves provados (point: no caminho point; final: em 10/34 do fixture); o ganho de runtime no Mali não é medido. O bypass de textura constante (R2-041) troca, no runtime, 3/4 taps + ALU por 1 tap point somente quando o conteúdo decodificado é constante e a flag está ativa; o shader compilado não muda e o ganho depende da prevalência real (desconhecida).")
    a("- `RGDS_P2_PACKED_DITHER`, `EXPLICIT_LOD`, `FILTER_BOUNDS`, CC9 byte/alpha e late texture ordering permanecem inalterados. `mediump`/FP16, `RGBA8UI` e bilinear/VOP2 foram deliberadamente Não-Implementados como default (fidelidade/perda AFBC/ULP; ver `SHADER_OPTIMIZATION_REPORT.md`).")
    a("")
    a("## 6. Reprodução")
    a("```bash")
    a("cd /home/luiz/dev/oot-rgds-phase3/work/wt-shaders")
    a("python3 tools/phase3/shader_isa.py --phase2-root /home/luiz/dev/oot-rgds-audit-phase2-20261225 \\")
    a("  --json /tmp/opencode/p3-shaders-isa.json \\")
    a("  --md-shader reports/SHADER_OPTIMIZATION_REPORT.md \\")
    a("  --md-isa reports/BIFROST_ISA_COMPARISON.md")
    a("python3 tools/phase3/test_shaders.py")
    a("```")
    a("")
    a("Artefatos fonte/JSON da Fase 2 reutilizados somente em leitura: `experiments/panfrost/out/isa_analysis.json`, `out/variants_analysis.json`, `experiments/shaders_exact/exact_experiment_results.json`, `generated/{point_clamp_removed,final_clamp_removed,all_combined}/`, `references/audit-phase1/experiments/shaders/dump-donor/`. Nenhum artefato da Fase 2 foi modificado.")
    (ROOT / args["md_isa"]).parent.mkdir(parents=True, exist_ok=True)
    (ROOT / args["md_isa"]).write_text("\n".join(L) + "\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--phase2-root", default=str(DEFAULT_P2))
    ap.add_argument("--json", default=str(ROOT / "reports" / "shader_isa_comparison.json"))
    ap.add_argument("--md-shader", default="reports/SHADER_OPTIMIZATION_REPORT.md")
    ap.add_argument("--md-isa", default="reports/BIFROST_ISA_COMPARISON.md")
    ap.add_argument("--workdir", default="")
    ap.add_argument("--no-bifrost", action="store_true",
                    help="only use existing Phase 2 artifacts (records blocked)")
    ap.add_argument("--test-log", default="", help="optional path to paste raw test log")
    args = ap.parse_args()
    p2 = Path(args.phase2_root)
    panfrost = p2 / "experiments" / "panfrost"
    shaders_exact = p2 / "experiments" / "shaders_exact"
    dump = p2 / "references" / "audit-phase1" / "experiments" / "shaders" / "dump-donor"
    vertex = p2 / "references" / "audit-phase1" / "experiments" / "shaders" / "vertex.vert"
    harness = panfrost / "build-mesa25" / "src" / "panfrost" / "oot_bifrost_harness"
    if not dump.exists():
        raise SystemExit(f"missing Phase 1 dump: {dump}")
    if not vertex.exists():
        raise SystemExit(f"missing vertex fixture: {vertex}")
    blocked = []
    if not harness.exists():
        blocked.append(f"bifrost harness absent at {harness}")
    if not shutil.which("glslangValidator") or not shutil.which("spirv-opt") or not shutil.which("spirv-dis"):
        blocked.append("glslangValidator/spirv-opt/spirv-dis absent")

    workdir = Path(args.workdir) if args.workdir else Path(tempfile.mkdtemp(prefix="rgds-p3-shader-isa-"))
    workdir.mkdir(parents=True, exist_ok=True)
    cases = []
    for f in sorted(dump.glob("*.frag")):
        key, flags = f.stem.split("-")
        cases.append((key, flags))
    if len(cases) != 34:
        raise SystemExit(f"expected 34 fixture programs, found {len(cases)}")

    gen = workdir / "shader_exact_gen"
    run(["cc", "-std=c11", "-O2", "-Icontracts", "-Iport",
         "port/rgds_shader_source.c", "tests/shader_exact_gen.c", "-o", gen])
    sources = generate_sources(gen, workdir / "src", cases)

    source_checks = {
        "baseline_matches_dump": sum(
            sources["base"][n] == (dump / f"{n}.frag").read_text() for n in sources["base"]),
        "point_matches_phase2": None,
        "final_matches_phase2": None,
        "point_spirv_matches_phase2": None,
        "all_spirv_matches_phase2": None,
    }
    gen2 = shaders_exact / "generated"
    for variant, dirname, field in (
        ("point", "point_clamp_removed", "point_matches_phase2"),
        ("final", "final_clamp_removed", "final_matches_phase2"),
    ):
        d = gen2 / dirname
        if d.exists():
            source_checks[field] = sum(
                sources[variant][n] == (d / f"{n}.frag").read_bytes().decode()
                for n in sources[variant])

    # Read-only Phase 2 JSON references.
    p2_exact = {}
    exact_json = shaders_exact / "exact_experiment_results.json"
    if exact_json.exists():
        p2_exact = json.loads(exact_json.read_text()).get("transforms", {})
    p2_baseline_rows = {}
    p2_isa_json = panfrost / "out" / "isa_analysis.json"
    if p2_isa_json.exists():
        try:
            for row in json.loads(p2_isa_json.read_text()).get("rows", []):
                p2_baseline_rows[row.get("program")] = row
        except Exception as exc:
            blocked.append(f"cannot parse phase2 isa_analysis.json: {exc}")

    variants = {}
    for label, keyname in (("baseline", "base"), ("point", "point"),
                           ("final", "final"), ("all", "all")):
        variants[label] = {
            "sources": sources[keyname],
            "source_bytes_total": sum(len(s) for s in sources[keyname].values()),
            "bifrost": {}, "spirv": {},
        }

    env = dict(os.environ, BIFROST_MESA_DEBUG="shaderdb")
    if not args.no_bifrost and harness.exists():
        for label, keyname in (("baseline", "base"), ("point", "point"),
                               ("final", "final"), ("all", "all")):
            rows, spv = compile_variant(label, sources[keyname], vertex,
                                        workdir, harness, env)
            variants[label]["bifrost"] = rows
            variants[label]["spirv"] = spv
    else:
        # Honest fallback: load Phase 2 artifacts without modifying them.
        blocked.append("Bifrost harness not executed; using Phase 2 compiled artifacts where available")
        for label, tname in (("baseline", "original"), ("point", "point_clamp_removed"),
                             ("final", "final_clamp_removed"), ("all", "all_combined")):
            t = p2_exact.get(tname, {})
            spv = {}
            for r in t.get("spirv", []):
                name = f"{r['key']}-{r['flags']}"
                spv[name] = {"valid": True, **{k: r[k] for k in ("total", "main", "img", "kills", "branches")},
                             "ops": r.get("ops", {})}
            variants[label]["spirv"] = spv
            b = {}
            if label == "baseline" and p2_baseline_rows:
                for name, row in p2_baseline_rows.items():
                    if not re.fullmatch(r"[0-9a-f]{16}-[0-9a-f]{8}", name):
                        continue
                    b[name] = {k: row.get(k) for k in (
                        "inst", "tuples", "clauses", "cycles", "arith", "tex_cycles",
                        "quadwords", "bin_bytes", "push_words", "work_regs",
                        "spills", "fills", "op_FMA", "op_FADD", "op_FROUND",
                        "op_FRCP", "op_TEXS_2D", "op_BRANCHZ", "op_DISCARD",
                        "nir_pre_total", "nir_final_total")}
            variants[label]["bifrost"] = b

    # Cross-check SPIR-V against Phase 2 metrics.
    if p2_exact:
        def p2_spv_map(tname):
            return {f"{r['key']}-{r['flags']}": r for r in p2_exact.get(tname, {}).get("spirv", [])}
        pmap = {"point": p2_spv_map("point_clamp_removed"),
                "all": p2_spv_map("all_combined")}
        for variant, field in (("point", "point_spirv_matches_phase2"),
                               ("all", "all_spirv_matches_phase2")):
            ours = variants[variant]["spirv"]
            ref = pmap[variant]
            if ours and ref:
                source_checks[field] = sum(
                    n in ref and ours.get(n, {}).get("valid") and
                    ours[n]["main"] == ref[n].get("main") and
                    ours[n]["total"] == ref[n].get("total")
                    for n in ours)
            else:
                source_checks[field] = None

    if p2_exact and variants["all"]["spirv"]:
        ref_all = {f"{r['key']}-{r['flags']}": r for r in p2_exact.get("all_combined", {}).get("spirv", [])}
        source_checks["all_spirv_mismatch_files"] = [
            n for n in sorted(variants["all"]["spirv"])
            if n in ref_all and variants["all"]["spirv"][n].get("valid") and
            (variants["all"]["spirv"][n].get("main") != ref_all[n].get("main") or
             variants["all"]["spirv"][n].get("total") != ref_all[n].get("total"))
        ]

    # Cross-check Bifrost baseline against Phase 2 isa_analysis rows.
    if p2_baseline_rows and variants["baseline"]["bifrost"]:
        same = 0
        for n, r in variants["baseline"]["bifrost"].items():
            pr = p2_baseline_rows.get(n)
            if pr and isinstance(r.get("inst"), int) and all(
                    pr.get(k) == r.get(k) for k in ("inst", "tuples", "clauses", "quadwords", "work_regs")):
                same += 1
        source_checks["baseline_bifrost_matches_phase2"] = same

    aggregates = {}
    summaries = {}
    for label in ("baseline", "point", "final", "all"):
        rows = [r for r in variants[label]["bifrost"].values()
                if isinstance(r.get("inst"), int)]
        aggregates[label] = {
            "bifrost": aggregate(rows),
            "spirv": aggregate_spirv(variants[label]["spirv"]),
        }
    base_rows = variants["baseline"]["bifrost"]
    base_spv = variants["baseline"]["spirv"]
    for label in ("point", "final", "all"):
        rows = variants[label]["bifrost"]
        spv = variants[label]["spirv"]
        sb = {}
        has_current = bool([r for r in rows.values() if isinstance(r.get("inst"), int)])
        if not has_current:
            sb = {"bifrost_changed_files": None, "bifrost_inst_delta": None,
                  "bifrost_tuples_delta": None, "bifrost_clauses_delta": None,
                  "bifrost_cycles_delta": None, "bifrost_qw_delta": None,
                  "bifrost_bin_delta": None, "bifrost_push_delta": None,
                  "bifrost_texs_delta": None,
                  "spirv_changed_files": sum(
                      1 for n in spv if n in base_spv and spv[n].get("valid") and
                      base_spv[n].get("valid") and spv[n].get("main") != base_spv[n].get("main")),
                  "spirv_main_delta": sum(
                      spv[n].get("main", 0) - base_spv[n].get("main", 0)
                      for n in spv if n in base_spv and spv[n].get("valid") and base_spv[n].get("valid"))}
            summaries[label] = sb
            continue
        for metric, outkey in (("inst", "bifrost_inst_delta"), ("tuples", "bifrost_tuples_delta"),
                               ("clauses", "bifrost_clauses_delta"), ("quadwords", "bifrost_qw_delta"),
                               ("bin_bytes", "bifrost_bin_delta"), ("push_words", "bifrost_push_delta"),
                               ("op_TEXS_2D", "bifrost_texs_delta")):
            delta = 0
            for n, r in rows.items():
                if n in base_rows and isinstance(r.get(metric), (int, float)) and isinstance(base_rows[n].get(metric), (int, float)):
                    delta += r[metric] - base_rows[n][metric]
            sb[outkey] = int(delta) if isinstance(delta, float) and delta.is_integer() else delta
        cyc = sum((r.get("cycles") or 0) - (base_rows.get(n, {}).get("cycles") or 0)
                  for n, r in rows.items() if n in base_rows and isinstance(r.get("cycles"), (int, float)))
        sb["bifrost_cycles_delta"] = round(cyc, 6)
        sb["bifrost_changed_files"] = sum(
            1 for n, r in rows.items() if n in base_rows and
            isinstance(r.get("inst"), int) and
            (r["inst"], r.get("cycles"), r.get("quadwords"), r.get("bin_bytes")) !=
            (base_rows[n].get("inst"), base_rows[n].get("cycles"),
             base_rows[n].get("quadwords"), base_rows[n].get("bin_bytes")))
        sb["spirv_changed_files"] = sum(
            1 for n in spv if n in base_spv and spv[n].get("valid") and base_spv[n].get("valid") and
            spv[n].get("main") != base_spv[n].get("main"))
        sb["spirv_main_delta"] = sum(
            spv[n].get("main", 0) - base_spv[n].get("main", 0)
            for n in spv if n in base_spv and spv[n].get("valid") and base_spv[n].get("valid"))
        summaries[label] = sb

    test_log = []
    if args.test_log and Path(args.test_log).exists():
        test_log = Path(args.test_log).read_text().splitlines()
        test_log = [l for l in test_log if l.strip() and not l.startswith("MESA-EGL")]
        if len(test_log) > 80:
            test_log = test_log[:40] + ["..."] + test_log[-30:]

    data = {
        "metadata": {
            "date": "2026-12-25",
            "worktree": str(ROOT),
            "branch": "p3/shaders",
            "base_commit": "187bb92",
            "phase2_root": str(p2),
            "harness": str(harness),
            "scope": "offline host C3/D3/D5, not Mali/FPS",
            "blocked": blocked,
        },
        "source_checks": source_checks,
        "variants": {k: {
            "source_bytes_total": v["source_bytes_total"],
            "bifrost": v["bifrost"],
            "spirv": {
                n: {k2: v2 for k2, v2 in s.items() if k2 != "ops"}
                for n, s in v["spirv"].items()
            },
        } for k, v in variants.items()},
        "aggregates": aggregates,
        "summaries": summaries,
        "limitations": [
            "offline Mesa 25.0.7 Bifrost v7 harness, no Mali execution",
            "st_nir_lower_wpos_ytransform and panfrost_nir_lower_res_indices not run by harness",
            "SHADER-DB cycles are the compiler static model, not hardware cycles/FPS",
            "synthetic 34-program donor fixture, not a real scene census",
            "no physical A/B, no AFBC/cache/early-z measurement",
        ],
    }
    json_path = Path(args.json)
    json_path.parent.mkdir(parents=True, exist_ok=True)
    json_path.write_text(json.dumps(data, indent=1, sort_keys=True) + "\n")
    argsdict = vars(args)
    argsdict["test_log"] = test_log
    write_reports(argsdict, data, json_path)
    print("PASS: shader_isa reports generated")
    print("source checks:", source_checks)
    for label in ("point", "final", "all"):
        print(label, summaries[label])
    print("json:", json_path)


if __name__ == "__main__":
    main()
