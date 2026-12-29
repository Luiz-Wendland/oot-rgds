#!/usr/bin/env python3
"""Offline AArch64 / Cortex-A55 code-size and codegen report for Phase 3 CPU.

This compiles real port modules and the donor GBI/audio microcode TUs with the
Phase 3 Buildroot AArch64 GCC toolchain, without linking or running the game.
It records section sizes, function sizes, instruction/call counts for key
functions, ISA/undefined-symbol diffs, and writes CSV/JSON/summary.md.

Nothing here is a Cortex-A55 runtime measurement.  Object sizes and static
instruction counts are compiler/codegen evidence only.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import csv
import json
import os
import re
import shlex
import subprocess
import sys
from pathlib import Path

# No machine-specific defaults: pass --toolchain/--donor or set
# RGDS_TOOLCHAIN/RGDS_DONOR. The SDK can be built from public sources
# with tools/ci_banana_sdk.sh.
DEFAULT_TOOLCHAIN = Path(os.environ.get("RGDS_TOOLCHAIN", "sdk/toolchain/bin"))
DEFAULT_DONOR = Path(os.environ.get("RGDS_DONOR", "donor"))

# (logical name, relative source path in repo, kind)
CORE_MODULES = [
    ("rgds_panel", "port/rgds_panel.c", "host"),
    ("rgds_replay_record", "port/rgds_replay_record.c", "host"),
    ("rgds_replay_state", "port/rgds_replay_state.c", "host"),
    ("gfx_rgds_gles", "port/gfx_rgds_gles.c", "host"),
    ("banana_game_loop", "port/banana_game_loop.c", "host"),
    ("banana_audio", "port/banana_audio.c", "host"),
    ("native_audio", "port/native_audio.c", "game"),
    ("donor_gfx_pc", "port/src/gfx/gfx_pc.c", "donor_host"),
    ("donor_audio_microcode", "port/src/audio_microcode.c", "donor_game"),
]

# Additional cold/near-cold TUs useful for a selective -Os decision.
EXTRA_MODULES = [
    ("rgds_settings_store", "port/rgds_settings_store.c", "host"),
    ("rgds_settings_panel", "port/rgds_settings_panel.c", "host"),
    ("platform_ui", "port/platform_ui.c", "host"),
    ("platform_identity", "port/platform_identity.c", "host"),
    ("platform_settings", "port/platform_settings.c", "host"),
    ("banana_platform", "port/banana_platform.c", "host"),
    ("runtime_telemetry", "port/runtime_telemetry.c", "host"),
    ("runtime_audio", "port/runtime_audio.c", "host"),
    ("perf_overlay", "port/perf_overlay.c", "host"),
    ("native_sram", "port/native_sram.c", "host"),
    ("frame_clock", "port/frame_clock.c", "host"),
    ("panel_frame", "port/panel_frame.c", "host"),
    ("rgds_compositor", "port/rgds_compositor.c", "host"),
    ("rgds_render_targets", "port/rgds_render_targets.c", "host"),
    ("rgds_shader_source", "port/rgds_shader_source.c", "host"),
    ("rgds_texture_resources", "port/rgds_texture_resources.c", "host"),
]

MODULES = CORE_MODULES + EXTRA_MODULES
REQUIRED_MODULES = {m[0] for m in CORE_MODULES}

# Requested key functions (matched exactly, else as the largest <name>.* clone).
KEY_FUNCS = {
    "rgds_panel": ["rgds_panel_draw", "rgds_panel_poll"],
    "rgds_replay_record": ["rgds_record_append", "rgds_record_publish_sealed", "rgds_record_upload"],
    "rgds_replay_state": ["rgds_replay_apply"],
    "gfx_rgds_gles": [
        "draw_recorded_impl", "draw_geometry", "submit_replay_batch",
        "rgds_gles_record_batch", "rgds_gles_record_seal", "rgds_gles_compose",
        "rgds_gles_open", "ensure_canonical",
    ],
    "banana_game_loop": [
        "logic_record", "PortRgds_RunUpdate", "refresh_ranges", "wait_until",
        "service_due_audio", "Port3ds_AudioTaskRun", "PortRgds_AudioRangeOk",
    ],
    "banana_audio": [
        "Port3ds_AudioSubmit", "rgds_audio_observe_queue",
        "rgds_audio_stats", "report_signal",
    ],
    "native_audio": [
        "rgds_audio_mix_player", "rgds_audio_envelope", "sequence_bytes",
        "rgds_audio_dma_sample_data",
    ],
    "donor_gfx_pc": [
        "gfx_run_dl", "gfx_sp_tri1_impl", "gfx_pack_tri",
        "gfx_texture_cache_lookup", "gfx_dp_load_tile", "gfx_upload_texture",
    ],
    "donor_audio_microcode": [
        "PortAudio_RunTask", "aADPCMdecImpl", "adpcm_dec_scalar",
        "aMixImpl", "mix_scalar", "aEnvMixerImpl", "envmix_scalar",
        "aResampleImpl", "aFilterImpl", "aInterleaveImpl",
    ],
    "rgds_settings_store": ["rgds_settings_default_path", "rgds_settings_store_load"],
}

# Variant: arch flags + optimization flag (None keeps -O2) + extra flags.
VARIANTS = {
    "base_o2": {"arch": ["-march=armv8-a"], "opt": None, "extra": []},
    "mtune_a55_o2": {"arch": ["-march=armv8-a", "-mtune=cortex-a55"], "opt": None, "extra": []},
    "mcpu_a55_o2": {"arch": ["-mcpu=cortex-a55"], "opt": None, "extra": []},
    "base_os": {"arch": ["-march=armv8-a"], "opt": "-Os", "extra": []},
    "mtune_a55_os": {"arch": ["-march=armv8-a", "-mtune=cortex-a55"], "opt": "-Os", "extra": []},
    "base_o3": {"arch": ["-march=armv8-a"], "opt": "-O3", "extra": []},
    "mtune_a55_o3": {"arch": ["-march=armv8-a", "-mtune=cortex-a55"], "opt": "-O3", "extra": []},
    "mtune_a55_o2_sections": {
        "arch": ["-march=armv8-a", "-mtune=cortex-a55"], "opt": None,
        "extra": ["-ffunction-sections", "-fdata-sections"],
    },
    "mtune_a55_o2_min": {
        "arch": ["-march=armv8-a", "-mtune=cortex-a55"], "opt": None,
        "extra": ["-fno-asynchronous-unwind-tables", "-fno-unwind-tables", "-fno-ident"],
    },
}

GAME_DEFS = [
    "-DPORT_RGDS_NATIVE", "-DCOMPILER_GCC", "-DNON_MATCHING", "-DAVOID_UB",
    "-DPLATFORM_N64=1", "-DPLATFORM_GC=0", "-DPLATFORM_IQUE=0",
    "-DOOT_VERSION=NTSC_1_0", "-DOOT_REVISION=0", "-DOOT_REGION=REGION_US",
    "-DLIBULTRA_VERSION=LIBULTRA_VERSION_I", "-DLIBULTRA_PATCH=1",
    "-DDEBUG_FEATURES=0", "-DNDEBUG", "-DF3DEX_GBI_2", "-D_LANGUAGE_C",
    "-DMML_VERSION=MML_VERSION_OOT", "-D_MIPS_SZINT=32", "-D_MIPS_SZLONG=64",
    "-D_MIPS_SZPTR=64",
]


def run(cmd, cwd=None, check=True, timeout=180):
    p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True,
                       timeout=timeout)
    if check and p.returncode != 0:
        raise RuntimeError(f"command failed ({p.returncode}): {' '.join(map(str, cmd))}\n{p.stderr[:2000]}")
    return p


def tool_paths(toolchain: Path):
    prefix = "aarch64-buildroot-linux-gnu-"
    out = {}
    for key, name in [("cc", "gcc"), ("size", "size"), ("nm", "nm"),
                      ("objdump", "objdump"), ("readelf", "readelf"),
                      ("ld", "ld")]:
        p = toolchain / (prefix + name)
        if not p.exists():
            raise SystemExit(f"missing toolchain binary: {p}")
        out[key] = str(p)
    return out


def version_of(cmd, lines=1):
    p = run([cmd, "--version"], check=False)
    text = (p.stdout or p.stderr).strip().splitlines()
    return " | ".join(text[:lines])


def world_flags(kind, root: Path, donor: Path, tools, gcc_inc: str):
    """Flags matching Makefile.native (with donor headers read-only)."""
    inc_host = [
        "-I" + str(root / "port"),
        "-I" + str(root / "port" / "abi"),
        "-I" + str(donor / "include"),
        "-I" + str(donor / "port" / "include"),
        "-I" + str(donor / "port" / "src"),
        "-I" + str(donor / "port" / "src" / "gfx"),
        "-I" + str(donor / "port" / "src" / "gfx" / "PR"),
        "-I" + str(root / "contracts" / "sdl2"),
    ]
    host_common = [
        "-std=gnu11", "-DPORT_RGDS_NATIVE", "-D_LANGUAGE_C", "-DF3DEX_GBI_2",
        "-fno-strict-aliasing", "-funsigned-char", "-fno-pie",
    ] + inc_host + ["-include", str(root / "port" / "native_platform_abi.h")]
    game_common = [
        "-std=gnu90", "-fno-builtin", "-fno-toplevel-reorder",
        "-Werror=implicit-function-declaration", "-Wno-multichar",
    ] + GAME_DEFS + [
        "-I" + str(root / "port" / "abi"),
        "-include", str(root / "port" / "native_platform_abi.h"),
        "-I" + str(root / "port" / "abi" / "freestanding"),
        "-nostdinc", "-isystem", gcc_inc,
        "-I" + str(donor / "include"),
        "-I" + str(donor / "port" / "include"),
        "-I" + str(donor / "port" / "src"),
        "-I" + str(donor / "port" / "src" / "gfx"),
        "-I" + str(donor / "port" / "src" / "gfx" / "PR"),
        "-I" + str(donor / "include" / "libc"),
        "-I" + str(donor / "include" / "audio"),
        "-I" + str(donor / "src"),
        "-I" + str(root / "port"),
        "-I" + str(root),
    ]
    if kind in ("host", "donor_host"):
        return host_common
    if kind in ("game", "donor_game"):
        return ["-fno-strict-aliasing", "-funsigned-char", "-fno-pie"] + game_common
    raise ValueError(kind)


def source_path(module, rel, kind, root: Path, donor: Path):
    return (donor / rel) if kind.startswith("donor") else (root / rel)


def build_command(module, rel, kind, variant_name, root, donor, tools, gcc_inc):
    v = VARIANTS[variant_name]
    src = source_path(module, rel, kind, root, donor)
    opt = v["opt"] or "-O2"
    cmd = [tools["cc"]] + v["arch"] + v["extra"] + [opt, "-g"]
    cmd += world_flags(kind, root, donor, tools, gcc_inc)
    return cmd + ["-c", str(src)]


def compile_one(task):
    (variant_name, module, rel, kind, root, donor, tools, gcc_inc,
     build_dir) = task
    src = source_path(module, rel, kind, root, donor)
    obj = build_dir / "obj" / variant_name / f"{module}.o"
    log = build_dir / "logs" / f"{variant_name}__{module}.compile.log"
    obj.parent.mkdir(parents=True, exist_ok=True)
    log.parent.mkdir(parents=True, exist_ok=True)
    cmd = build_command(module, rel, kind, variant_name, root, donor, tools, gcc_inc)
    if not src.exists():
        return {"variant": variant_name, "module": module, "ok": False,
                "error": f"missing source {src}", "cmd": cmd, "obj": str(obj)}
    p = subprocess.run(cmd + ["-o", str(obj)], capture_output=True, text=True, timeout=180)
    log.write_text("$ " + " ".join(shlex.quote(x) for x in cmd + ["-o", str(obj)]) + "\n"
                   + p.stdout + p.stderr)
    if p.returncode != 0:
        return {"variant": variant_name, "module": module, "ok": False,
                "error": (p.stderr.strip().splitlines() or ["compile failed"])[-1],
                "cmd": cmd, "obj": str(obj)}
    return {"variant": variant_name, "module": module, "ok": True,
            "cmd": cmd, "obj": str(obj), "log": str(log)}


def parse_default_size(tools, obj):
    p = run([tools["size"], obj])
    lines = [ln for ln in p.stdout.splitlines() if ln.strip()]
    # Header then one data line.
    parts = lines[-1].split()
    return {"size_text": int(parts[0]), "data": int(parts[1]),
            "bss": int(parts[2]), "dec": int(parts[3])}


def parse_sections(tools, obj):
    p = run([tools["size"], "-A", obj])
    vals = {"text": 0, "rodata": 0, "eh_frame": 0, "data": 0, "bss": 0}
    for line in p.stdout.splitlines():
        m = re.match(r"^\s*(\S+)\s+(\d+)\s+\d+\s*$", line)
        if not m:
            continue
        sec, n = m.group(1), int(m.group(2))
        if sec == ".text" or sec.startswith(".text."):
            vals["text"] += n
        elif sec.startswith(".rodata"):
            vals["rodata"] += n
        elif sec.startswith(".eh_frame"):
            vals["eh_frame"] += n
        elif sec == ".data" or sec.startswith(".data."):
            vals["data"] += n
        elif sec == ".bss" or sec.startswith(".bss."):
            vals["bss"] += n
    d = parse_default_size(tools, obj)
    vals.update(d)
    vals["obj_bytes"] = os.path.getsize(obj)
    return vals


def parse_nm_sizes(tools, obj):
    p = run([tools["nm"], "--print-size", "--size-sort", obj])
    sizes = {}
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) >= 4 and parts[2] in ("T", "t", "W", "w"):
            try:
                sizes[" ".join(parts[3:])] = int(parts[1], 16)
            except ValueError:
                pass
    return sizes


def parse_disasm(tools, obj):
    """Return (per_function_mnemonic_counts, global_histogram)."""
    p = run([tools["objdump"], "-d", "--no-show-raw-insn", obj])
    funcs = {}
    hist = {}
    cur = None
    label_re = re.compile(r"^[0-9a-fA-F]+\s+<(.+)>:$")
    insn_re = re.compile(r"^\s*[0-9a-fA-F]+:\s+(\S+)")
    for line in p.stdout.splitlines():
        s = line.strip()
        m = label_re.match(s)
        if m:
            cur = m.group(1)
            funcs.setdefault(cur, {})
            continue
        m = insn_re.match(line)
        if m and cur is not None:
            mn = m.group(1).lower()
            # objdump may append a comment marker without whitespace? split guard.
            if mn.startswith("//"):
                continue
            funcs[cur][mn] = funcs[cur].get(mn, 0) + 1
            hist[mn] = hist.get(mn, 0) + 1
    return funcs, hist


ALIASES = {
    # -Os merges the static impl into its sole wrapper in this TU.
    "gfx_sp_tri1_impl": ["gfx_sp_tri1"],
}


def match_symbol(sizes, requested):
    if requested in sizes:
        return requested
    cands = [n for n in sizes if n.startswith(requested + ".")]
    if not cands:
        for alias in ALIASES.get(requested, []):
            if alias in sizes:
                return alias
            cands = [n for n in sizes if n.startswith(alias + ".")]
            if cands:
                break
    if not cands:
        return None
    return max(cands, key=lambda n: sizes[n])


def func_metrics(counts):
    insns = sum(counts.values())
    bl = counts.get("bl", 0) + counts.get("blx", 0)
    blr = counts.get("blr", 0)
    branches = sum(c for k, c in counts.items()
                   if k == "b" or k.startswith("b.") or k in ("cbz", "cbnz", "tbz", "tbnz"))
    return {
        "instructions": insns,
        "bl_calls": bl,
        "blr_calls": blr,
        "calls_total": bl + blr,
        "direct_branches": branches,
        "ret_count": counts.get("ret", 0),
    }


def parse_readelf(tools, obj):
    hdr = run([tools["readelf"], "-h", obj]).stdout
    info = {}
    for key in ("Class", "Type", "Machine", "Flags"):
        m = re.search(rf"^\s*{key}:\s*(.+)$", hdr, re.MULTILINE)
        if m:
            info[key.lower()] = m.group(1).strip()
    attrs = run([tools["readelf"], "-A", obj], check=False).stdout.strip()
    info["arm_attributes_nonempty"] = bool(attrs)
    secs = run([tools["readelf"], "-S", obj], check=False).stdout
    info["has_arm_attributes_section"] = ".ARM.attributes" in secs
    return info


def parse_undef(tools, obj):
    p = run([tools["nm"], "-u", obj], check=False)
    out = []
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) >= 2 and parts[0] == "U":
            out.append(parts[1])
    return sorted(out)


def macro_probe(tools, variant_name):
    v = VARIANTS[variant_name]
    cmd = [tools["cc"]] + v["arch"] + ["-dM", "-E", "-x", "c", "/dev/null"]
    p = run(cmd, check=False)
    keep = re.compile(r"^#define (__ARM_ARCH|__ARM_ARCH_8A|__ARM_ARCH_ISA_A64|__ARM_ARCH_PROFILE|__ARM_NEON|__ARM_FEATURE_|__ARM_FP|__ARM_FP16)")
    out = {}
    for line in p.stdout.splitlines():
        if keep.match(line):
            parts = line.split(None, 2)
            if len(parts) == 3:
                out[parts[1]] = parts[2]
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--root", default=str(Path(__file__).resolve().parents[2]))
    ap.add_argument("--toolchain", default=os.environ.get("RGDS_TOOLCHAIN", str(DEFAULT_TOOLCHAIN)))
    ap.add_argument("--donor", default=os.environ.get("RGDS_DONOR", str(DEFAULT_DONOR)))
    ap.add_argument("--out", default=None)
    ap.add_argument("--build-dir", default=None)
    ap.add_argument("--jobs", type=int, default=min(8, os.cpu_count() or 4))
    args = ap.parse_args(argv)

    root = Path(args.root).resolve()
    donor = Path(args.donor).resolve()
    toolchain = Path(args.toolchain).resolve()
    out = Path(args.out).resolve() if args.out else (root / "experiments" / "phase3_cpu")
    build_dir = Path(args.build_dir).resolve() if args.build_dir else (out / "build")
    out.mkdir(parents=True, exist_ok=True)
    build_dir.mkdir(parents=True, exist_ok=True)

    tools = tool_paths(toolchain)
    gcc_inc = run([tools["cc"], "-march=armv8-a", "-print-file-name=include"]).stdout.strip()

    versions = {
        "gcc": version_of(tools["cc"]),
        "ld": version_of(tools["ld"]),
        "binutils_size": version_of(tools["size"]),
        "binutils_objdump": version_of(tools["objdump"]),
        "python": sys.version.split()[0],
    }
    try:
        donor_commit = run(["git", "-C", str(donor), "rev-parse", "HEAD"]).stdout.strip()
    except Exception:
        donor_commit = "unknown"
    try:
        root_commit = run(["git", "-C", str(root), "rev-parse", "HEAD"]).stdout.strip()
    except Exception:
        root_commit = "unknown"

    tasks = []
    for vname in VARIANTS:
        for module, rel, kind in MODULES:
            tasks.append((vname, module, rel, kind, root, donor, tools, gcc_inc, build_dir))
    comp_results = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as ex:
        futs = [ex.submit(compile_one, t) for t in tasks]
        for f in concurrent.futures.as_completed(futs):
            comp_results.append(f.result())

    ok = {(r["variant"], r["module"]): r for r in comp_results if r["ok"]}
    failures = sorted([r for r in comp_results if not r["ok"]],
                      key=lambda r: (r["variant"], r["module"]))
    required_failed = [r for r in failures
                       if r["module"] in REQUIRED_MODULES]
    if required_failed:
        for r in required_failed:
            print(f"REQUIRED COMPILE FAIL {r['variant']} {r['module']}: {r['error']}",
                  file=sys.stderr)
        print(f"see {build_dir}/logs/", file=sys.stderr)
        return 1

    # Representative compile commands for core modules in the four main variants.
    # The full matrix (all 25 modules x 9 variants) is produced by this script.
    core_req = {m[0] for m in CORE_MODULES}
    shown_variants = {"base_o2", "mtune_a55_o2", "mtune_a55_os", "mtune_a55_o3"}
    with open(out / "compile_commands.txt", "w") as f:
        f.write("# Representative commands (core modules; base_o2, mtune_a55_o2,\n"
                "# mtune_a55_os, mtune_a55_o3). The full matrix is generated by\n"
                "# tools/phase3/cpu_flags_report.py.\n")
        for r in sorted(comp_results, key=lambda x: (x["variant"], x["module"])):
            if not r["ok"] and r["module"] not in core_req:
                continue
            if r["ok"] and not (r["module"] in core_req and r["variant"] in shown_variants):
                continue
            cmd = " ".join(shlex.quote(str(x)) for x in r["cmd"])
            if r["ok"]:
                obj = build_dir / "obj" / r["variant"] / f"{r['module']}.o"
                f.write(cmd + " -o " + shlex.quote(str(obj)) + "\n")
            else:
                f.write("# FAILED: " + cmd + "\n")

    size_rows = []
    key_rows = []
    obj_meta = {}
    isa = {
        "toolchain": versions,
        "root_commit": root_commit,
        "donor_commit": donor_commit,
        "variants": {k: {"arch": v["arch"], "opt": v["opt"] or "-O2",
                         "extra": v["extra"]} for k, v in VARIANTS.items()},
        "macros": {v: macro_probe(tools, v) for v in VARIANTS},
        "modules": {},
        "readelf_attributes_nonempty": False,
        "has_arm_attributes_section": False,
        "new_mnemonics_vs_base": {},
        "undefined_symbols_changed_vs_base": {},
    }

    base_undef = {}
    base_mn = {}
    for vname in VARIANTS:
        for module, rel, kind in MODULES:
            r = ok.get((vname, module))
            if not r:
                continue
            obj = r["obj"]
            sec = parse_sections(tools, obj)
            sizes = parse_nm_sizes(tools, obj)
            func_sum = sum(sizes.values())
            size_rows.append({
                "variant": vname, "module": module, "world": kind,
                "source": rel,
                "size_text": sec["size_text"], "text": sec["text"],
                "rodata": sec["rodata"], "eh_frame": sec["eh_frame"],
                "data": sec["data"], "bss": sec["bss"], "dec": sec["dec"],
                "func_sum": func_sum, "func_count": len(sizes),
                "obj_bytes": sec["obj_bytes"],
            })
            if module in KEY_FUNCS or module in ("gfx_rgds_gles", "donor_gfx_pc",
                                                 "rgds_replay_state", "banana_audio"):
                funcs_dis, hist = parse_disasm(tools, obj)
                if vname == "base_o2":
                    base_undef[module] = parse_undef(tools, obj)
                    base_mn[module] = set(hist)
                if module in KEY_FUNCS:
                    for requested in KEY_FUNCS[module]:
                        sym = match_symbol(sizes, requested)
                        if sym is None:
                            key_rows.append({
                                "variant": vname, "module": module,
                                "requested": requested, "symbol": "",
                                "size_bytes": 0, "instructions": 0,
                                "bl_calls": 0, "blr_calls": 0,
                                "calls_total": 0, "direct_branches": 0,
                                "ret_count": 0,
                            })
                            continue
                        counts = funcs_dis.get(sym, {})
                        m = func_metrics(counts)
                        key_rows.append({
                            "variant": vname, "module": module,
                            "requested": requested, "symbol": sym,
                            "size_bytes": sizes[sym], **m,
                        })
                else:
                    # ISA checks still need disassembly for core modules.
                    pass
                # Store instruction sets for diff (core only).
                if module in (
                    "rgds_panel", "rgds_replay_record", "rgds_replay_state",
                    "gfx_rgds_gles", "banana_game_loop", "banana_audio",
                    "native_audio", "donor_gfx_pc", "donor_audio_microcode",
                ):
                    obj_meta.setdefault(vname, {})[module] = {
                        "undef": parse_undef(tools, obj) if vname != "base_o2" else base_undef[module],
                        "mnemonics": sorted(hist.keys()),
                        "top_mnemonics": sorted(hist.items(), key=lambda kv: (-kv[1], kv[0]))[:12],
                    }
            if module in ("gfx_rgds_gles", "donor_gfx_pc") and vname in (
                "base_o2", "mtune_a55_o2", "mcpu_a55_o2", "mtune_a55_os", "base_o3"
            ):
                info = parse_readelf(tools, obj)
                isa["modules"].setdefault(vname, {})[module] = info
                if info.get("arm_attributes_nonempty"):
                    isa["readelf_attributes_nonempty"] = True
                if info.get("has_arm_attributes_section"):
                    isa["has_arm_attributes_section"] = True

    # Comparisons against base.
    for vname in VARIANTS:
        if vname == "base_o2" or vname not in obj_meta:
            continue
        new_mn = {}
        undef_changed = {}
        for module, meta in obj_meta[vname].items():
            if module not in base_mn:
                continue
            diff = sorted(set(meta["mnemonics"]) - base_mn[module])
            if diff:
                new_mn[module] = diff
            bset, vset = set(base_undef.get(module, [])), set(meta["undef"])
            if bset != vset:
                undef_changed[module] = {
                    "added": sorted(vset - bset), "removed": sorted(bset - vset)
                }
        if new_mn:
            isa["new_mnemonics_vs_base"][vname] = new_mn
        if undef_changed:
            isa["undefined_symbols_changed_vs_base"][vname] = undef_changed

    # Write CSV files.
    size_fields = ["variant", "module", "world", "source", "size_text", "text",
                   "rodata", "eh_frame", "data", "bss", "dec", "func_sum",
                   "func_count", "obj_bytes"]
    with open(out / "size_matrix.csv", "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=size_fields)
        w.writeheader()
        for row in sorted(size_rows, key=lambda r: (r["module"], r["variant"])):
            w.writerow(row)

    key_fields = ["variant", "module", "requested", "symbol", "size_bytes",
                  "instructions", "bl_calls", "blr_calls", "calls_total",
                  "direct_branches", "ret_count"]
    with open(out / "key_functions.csv", "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=key_fields)
        w.writeheader()
        for row in sorted(key_rows, key=lambda r: (r["module"], r["requested"],
                                                  list(VARIANTS).index(r["variant"]))):
            w.writerow(row)

    with open(out / "isa_abi.json", "w") as f:
        json.dump(isa, f, indent=2, sort_keys=True)

    # Aggregate totals.
    core_names = [m[0] for m in CORE_MODULES]

    def totals(vname, names):
        rows = [r for r in size_rows if r["variant"] == vname and r["module"] in names]
        keys = ["size_text", "text", "rodata", "eh_frame", "data", "bss",
                "dec", "func_sum", "func_count"]
        return {k: sum(r[k] for r in rows) for k in keys}

    summary = {
        "core_modules": core_names,
        "extra_modules": [m[0] for m in EXTRA_MODULES],
        "failures": [{"variant": r["variant"], "module": r["module"],
                      "error": r["error"]} for r in failures],
        "totals_core": {v: totals(v, set(core_names)) for v in VARIANTS},
        "totals_all": {v: totals(v, {m[0] for m in MODULES}) for v in VARIANTS},
        "module_sizes_core": {
            m: {v: next((r for r in size_rows if r["variant"] == v and r["module"] == m), None)
                for v in VARIANTS}
            for m in core_names
        },
    }
    with open(out / "summary.json", "w") as f:
        json.dump(summary, f, indent=2, sort_keys=True)

    # Human-readable summary table (pt-BR headings, raw bytes).
    lines = []
    lines.append("# Resumo offline — cpu_flags_report.py\n")
    lines.append("Ferramenta: " + versions["gcc"])
    lines.append("Binutils/LD: " + versions["ld"])
    lines.append(f"root={root_commit} donor={donor_commit}\n")
    lines.append("## Somas dos módulos-núcleo (bytes; size_text = campo text do GNU size)\n")
    cols = ["base_o2", "mtune_a55_o2", "base_os", "mtune_a55_os", "base_o3",
            "mtune_a55_o3", "mtune_a55_o2_sections", "mtune_a55_o2_min"]
    lines.append("| módulo | " + " | ".join(cols) + " |")
    lines.append("|---|" + "---:|" * len(cols))
    for m in core_names:
        vals = []
        for v in cols:
            r = summary["module_sizes_core"][m].get(v)
            vals.append(str(r["size_text"]) if r else "—")
        lines.append(f"| {m} | " + " | ".join(vals) + " |")
    for k in ["size_text", "text", "rodata", "eh_frame", "data", "bss", "func_sum"]:
        vals = [str(summary["totals_core"][v][k]) for v in cols]
        lines.append(f"| **TOTAL {k}** | " + " | ".join(vals) + " |")
    lines.append("\n## Extra (Os seletivo) — text/rodata por módulo\n")
    lines.append("| módulo | base_o2 text | mtune_os text | delta % |")
    lines.append("|---|---:|---:|---:|")
    for m, rel, kind in EXTRA_MODULES:
        b = next((r for r in size_rows if r["variant"] == "base_o2" and r["module"] == m), None)
        o = next((r for r in size_rows if r["variant"] == "mtune_a55_os" and r["module"] == m), None)
        if b and o:
            pct = (o["text"] - b["text"]) * 100.0 / b["text"] if b["text"] else 0.0
            lines.append(f"| {m} | {b['text']} | {o['text']} | {pct:+.1f}% |")
    lines.append("\n## Funções-chave (size/instructions/calls)\n")
    kcols = ["base_o2", "mtune_a55_o2", "base_os", "mtune_a55_os", "mtune_a55_o3"]
    lines.append("| módulo/função | " + " | ".join(kcols) + " |")
    lines.append("|---|" + "---:|" * len(kcols))
    key_lookup = {(r["variant"], r["module"], r["requested"]): r for r in key_rows}
    for m, funcs in KEY_FUNCS.items():
        for req in funcs:
            if (("base_o2", m, req) not in key_lookup):
                continue
            cells = []
            for v in kcols:
                r = key_lookup.get((v, m, req))
                if r and r["symbol"]:
                    cells.append(f"{r['size_bytes']}/{r['instructions']}/{r['calls_total']}")
                else:
                    cells.append("—")
            lines.append(f"| {m}/{req} | " + " | ".join(cells) + " |")
    (out / "summary.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines[:40]))
    print(f"\nwrote {out/'size_matrix.csv'}, key_functions.csv, isa_abi.json, summary.json, summary.md")
    if failures:
        print(f"non-required compile failures: {len(failures)} (see logs)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
