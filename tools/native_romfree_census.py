#!/usr/bin/env python3
"""Compile every freestanding native game TU possible without private assets.

Use the actual Makefile.native census, flags and Gfx lowering. Do not create
mock assets or pretend a missing include is a successful compilation. Only
text diagnostics are retained; temporary objects and preprocessed C are
deleted, and no ROM or linked game executable is required.
"""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
MISSING = re.compile(r"fatal error:\s*(.+?): No such file or directory")
# Known local-only generation roots and names. Unrecognized missing includes
# are reported separately: they may be a bug in the source census or flags.
def generated(name):
    return (name.startswith(("assets/", "extracted/", "build/ntsc-1.0/"))
            or name in {"rgds_audio_constants.h", "rgds_message_spans.h", "text/message_data.h",
                        "text/message_data_staff.h"}
            or name.endswith((".inc.c", ".inc.h", ".inc")))

def run(argv, cwd, timeout=90):
    try:
        p = subprocess.run(argv, cwd=cwd, text=True, errors="replace",
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                           timeout=timeout)
        return p.returncode, p.stdout, p.stderr
    except subprocess.TimeoutExpired:
        return 124, "", "subprocess timed out"

def inspect(source, donor, cc, flags, work, host=False):
    with tempfile.TemporaryDirectory(dir=work, prefix="tu-") as directory:
        tmp = Path(directory)
        raw, fixed, obj = (tmp / n for n in ("raw.i", "fixed.i", "unit.o"))
        actual = str(ROOT / "port" / Path(source).name) if source.startswith("native/") else source
        staged = work/"source-only"/source
        if staged.is_file():
            actual = str(staged)
            flags = flags + ["-iquote"+str(donor/Path(source).parent)]
        commands = [
            ("preprocess", [cc, *flags, "-DPORT_RGDS_STATIC_FIXUPS",
                            "-E", "-P", actual, "-o", str(raw)]),
            ("lower", ["python3", str(ROOT/"tools/native_gfx_fixups.py"),
                       "lower", str(raw), str(fixed)]),
            ("compile", [cc, *flags, "-x", "cpp-output", "-c",
                         str(fixed), "-o", str(obj)]),
        ]
        if host:
            commands = [("compile", [cc, *flags, "-c", actual, "-o", str(obj)])]
        for stage, command in commands:
            rc, out, err = run(command, donor)
            if rc == 0:
                continue
            missing = sorted(set(MISSING.findall(err))) if stage in ("preprocess", "compile") else []
            if rc == 124:
                status = "timeout"
            elif missing:
                status = ("needs-generated-input" if all(map(generated, missing))
                          else "missing-other-include")
            else:
                status = "error"
            # Capped diagnostics, no .i/.o data. Keep the actual command
            # with ephemeral directory normalized for reproducibility.
            log = (err or out).replace(str(tmp), "<tmp>")
            return dict(source=source, status=status, stage=stage,
                        missing=missing,
                        command=shlex.join(command).replace(str(tmp), "<tmp>"),
                        diagnostic=log[:6000])
        # Keep only successful object files within the temporary tree for
        # the partial link. Source paths identify duplicate definitions.
        saved = work / "objects" / Path(source).with_suffix(".o")
        saved.parent.mkdir(parents=True, exist_ok=True)
        obj.replace(saved)
        return dict(source=source, status="compiled", kind="host" if host else "game")

def link_audit(cc, donor, work, results):
    objects = [str(work/"objects"/Path(r["source"]).with_suffix(".o"))
               for r in results if r["status"] == "compiled"]
    if not objects:
        return {"status": "no-objects", "count": 0}
    ld = subprocess.check_output([cc, "-print-prog-name=ld"], text=True).strip()
    nm = subprocess.check_output([cc, "-print-prog-name=nm"], text=True).strip()
    if not shutil.which(ld) or not shutil.which(nm):
        return {"status": "missing-binutils", "count": len(objects)}
    rsp = work/"objects.rsp"
    rsp.write_text("".join(shlex.quote(x)+"\n" for x in objects))
    merged = work/"partial.o"
    rc, out, err = run([ld, "-r", "-o", str(merged), "@"+str(rsp)], donor, timeout=180)
    report = {"status": "ok" if rc == 0 else "error", "count": len(objects),
              "diagnostic": (err or out).replace(str(work), "<tmp>")[:48000]}
    if rc != 0:
        return report
    rc, out, err = run([nm, "--undefined-only", "--format=posix", str(merged)], donor)
    if rc != 0:
        report.update(status="nm-error", diagnostic=err.replace(str(work), "<tmp>")[:6000])
        return report
    undefined = sorted(set(line.split()[0] for line in out.splitlines()
                           if len(line.split()) >= 2 and line.split()[1] == "U"))
    script_names = set()
    for name in ("rom_symbols.ld", "audio_syms_stub.ld", "port_stubs.ld"):
        script_names.update(re.findall(r"(?m)^\s*([A-Za-z_$][\w$]*)\s*=",
                                       (donor/"port"/name).read_text()))
    report["linker_script_names"] = sorted(set(undefined) & script_names)
    report["unresolved_partial_only"] = sorted(set(undefined) - script_names)
    # Missing assets, skipped TUs and target libc/SDL definitions are
    # expected at this stage. Do not convert them to fake stubs or call
    # them full-link failures.
    return report

def census_verdict(total, counts, partial):
    """Fail closed on missing/unknown results; never attest a full game link.

    A successful diagnostic with known missing generated inputs is blocked
    coverage, not failed source code and not a complete compile.
    """
    known = {"compiled", "needs-generated-input", "missing-other-include",
             "timeout", "error"}
    compiled = counts.get("compiled", 0)
    blocked = counts.get("needs-generated-input", 0)
    valid = (isinstance(total, int) and total > 0 and
             set(counts) <= known and
             all(type(n) is int and n >= 0 for n in counts.values()) and
             sum(counts.values()) == total and compiled > 0 and
             partial.get("status") == "ok" and
             partial.get("count") == compiled and
             not any(counts.get(k, 0) for k in
                     ("missing-other-include", "timeout", "error")))
    status = ("failed" if not valid else
              "blocked-generated-input" if blocked else "complete-source-census")
    return {
        "status": status,
        "complete_source_census": status == "complete-source-census",
        "full_build_verified": False,
        "compiled_units": compiled,
        "blocked_generated_units": blocked,
        "total_units": total,
    }


def census_exit(verdict, diagnostic_only=False):
    if verdict["status"] == "complete-source-census":
        return 0
    if verdict["status"] == "blocked-generated-input":
        return 0 if diagnostic_only else 2
    return 1


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--donor", type=Path, required=True)
    p.add_argument("--cc", default="aarch64-linux-gnu-gcc")
    p.add_argument("--jobs", type=int, default=min(4, os.cpu_count() or 1))
    p.add_argument("--report", type=Path, required=True)
    p.add_argument("--diagnostic-only", action="store_true",
                   help="allow expected generated-input blockers; never marks full build verified")
    p.add_argument("--sdl-root", type=Path, help="extracted target SDL2 development headers")
    p.add_argument("--public-inputs", action="store_true",
                   help="use only verified public donor-generated scalar audio declarations")
    p.add_argument("--header-contract", type=Path,
                   help="reviewed declaration-only contract; no ROM or private files")
    p.add_argument("--table-contract", type=Path,
                   help="reviewed scalar audio/message tables; no ROM or text content")
    p.add_argument("--vrom-contract", type=Path,
                   help="reviewed structural VROM plan and reservations")
    p.add_argument("--payload-contract", type=Path,
                   help="compiler-measured typed inline and overlay storage reservations")
    a = p.parse_args()
    if not 1 <= a.jobs <= 16:
        p.error("--jobs must be between 1 and 16")
    donor = a.donor.resolve()
    if not (donor/"port/include/3ds_segment_consts.h").is_file():
        p.error("expected patched donor checkout")
    cc = shutil.which(a.cc)
    if not cc:
        p.error("missing cross compiler")
    target = subprocess.check_output([cc, "-dumpmachine"], text=True).strip()
    if not target.startswith("aarch64") or "linux" not in target:
        p.error("AArch64 Linux compiler required")
    with tempfile.TemporaryDirectory(prefix="rgds-romfree-") as folder:
        work = Path(folder)
        plan = work/"plan"
        (plan/"generated").mkdir(parents=True)
        shutil.copyfile(donor/"port/include/3ds_segment_consts.h",
                        plan/"generated/3ds_segment_consts.h")
        if a.public_inputs:
            from native_romfree_audio import generate, generate_sizes
            (plan/"generated/rgds_audio_constants.h").write_text(generate(donor))
            generate_sizes(donor,plan/"generated")
        if a.table_contract:
            from native_romfree_tables import materialize
            materialize(json.loads(a.table_contract.read_text()),donor,plan/"generated")
        if a.vrom_contract:
            from native_romfree_layout import validate, donor_inputs, load_contract
            from native_message_spans import render
            from native_asset_pack import generate
            contract=load_contract(a.vrom_contract)
            vrom,_=validate(contract,*donor_inputs(donor))
            # The actual reviewed VROM constants, not the earlier placeholder
            # donor constants, must be used in all subsequent census TUs.
            real=work/"actual-plan"
            real.mkdir()
            generate(donor,real,vrom["groups"],vrom["layout"],vrom["original_vrom"],
                     vrom["native_vrom"],vrom["deltas"])
            for name in ("3ds_segment_consts.h","rom_symbols.ld","native_vrom_map.c"):
                shutil.copyfile(real/"generated"/name,plan/"generated"/name)
            (plan/"generated/rgds_message_spans.h").write_text(render(vrom))
        if a.payload_contract:
            from native_romfree_payload import materialize
            from native_romfree_headers import load_contract
            print("Source-only typed storage:",materialize(load_contract(a.payload_contract),donor,
                     work/"source-only",plan/"generated"),flush=True)
        # Use a separate generated include directory as the real second
        # pass does. Its values are donor constants, not a real VROM plan.
        make = ["make", "--no-print-directory", "-s", "-C", str(donor),
                "-f", str(ROOT/"Makefile.native"), "CC="+cc,
                "RGDS_ASSET_PLAN="+str(plan)]
        if a.sdl_root:
            sdl = a.sdl_root.resolve()/"usr/include"
            if not (sdl/"SDL2/SDL.h").is_file():
                p.error("target SDL header package missing SDL.h")
            make += ["SDL_CFLAGS=-I"+str(sdl/"SDL2")+" -I"+str(sdl/"aarch64-linux-gnu")+" -I"+str(sdl)]
        sources = subprocess.check_output(make+["native-game-census"], text=True).splitlines()
        flags = subprocess.check_output(make+["native-game-flags"], text=True).splitlines()
        from native_build_contract import GAME_LOCAL
        local_sources = {"native/" + name + ".c" for name in GAME_LOCAL}
        sources = [s for s in sources if s]
        flags = [s for s in flags if s]
        if not sources or len(sources) != len(set(sources)) or not all(
                s.endswith(".c") and not Path(s).is_absolute() and
                (ROOT/"port"/Path(s).name if s in local_sources else donor/s).is_file() for s in sources):
            raise SystemExit("invalid native game source census")
        if "-DPORT_RGDS_REPACKED_ASSETS" not in flags or "-DPORT_RGDS_NATIVE" not in flags:
            raise SystemExit("missing native second-pass flags")
        common = ["-fdiagnostics-color=never", "-fmax-errors=5"]
        contract_inc = []
        if a.header_contract:
            from native_romfree_headers import materialize, load_contract
            root = work/"declarations"
            materialize(load_contract(a.header_contract),root)
            # Search tracked donor source first. The metadata fills absent
            # declarations and never overwrites a real source header.
            contract_inc = ["-I"+str(root)]
        flags += contract_inc + common
        hosts = []
        if a.sdl_root:
            hosts = [s for s in subprocess.check_output(make+["native-host-census"], text=True).splitlines() if s]
            host_flags = [s for s in subprocess.check_output(make+["native-host-flags"], text=True).splitlines() if s] + contract_inc + common
            if len(set(sources+hosts)) != len(sources)+len(hosts) or not all(
                    (ROOT/"port"/Path(s).name if s.startswith("native/") else donor/s).is_file()
                    for s in hosts):
                raise SystemExit("invalid hosted source census")
        selected = set(subprocess.check_output(make+["native-donor-paths"],text=True).splitlines())
        donor_flags = flags + ["-include", str(ROOT/"port/native_donor_paths.h")]
        bindings = dict(line.split("\t",1) for line in subprocess.check_output(
            make+["native-service-bindings"],text=True).splitlines())
        jobs = [(s, (donor_flags if s in selected else flags) + bindings.get(s, "").split(), False) for s in sources] + [(s, host_flags, True) for s in hosts]
        print(f"ROM-free census: {len(sources)} game/port TUs, {len(hosts)} hosted TUs, {a.jobs} workers", flush=True)
        results = []
        with ThreadPoolExecutor(max_workers=a.jobs) as pool:
            for result in pool.map(lambda j: inspect(j[0], donor, cc, j[1], work, j[2]), jobs):
                results.append(result)
                if len(results) % 100 == 0:
                    print(f"{len(results)}/{len(jobs)}: {dict(Counter(r['status'] for r in results))}",
                          flush=True)
        counts = dict(sorted(Counter(r["status"] for r in results).items()))
        partial = link_audit(cc, donor, work, results)
        verdict = census_verdict(len(jobs), counts, partial)
        source_commit = subprocess.check_output(
            ["git", "-C", str(ROOT), "rev-parse", "HEAD"], text=True).strip()
        report = dict(scope="game/port and optional hosted sources, ROM-free partial link",
                      source_commit=source_commit, target=target, public_inputs=a.public_inputs,
                      declaration_contract=bool(a.header_contract),
                      table_contract=bool(a.table_contract), vrom_contract=bool(a.vrom_contract),
                      payload_contract=bool(a.payload_contract),
                      total=len(jobs), counts=counts,
                      partial_link=partial, results=results, validation=verdict)
        a.report.parent.mkdir(parents=True, exist_ok=True)
        a.report.write_text(json.dumps(report, indent=2)+"\n")
        lines = ["## Native ROM-free compilation census",
                 "", f"Total translation units: {len(jobs)} ({len(hosts)} hosted)", "",
                 "| Result | Units |", "|---|---:|"]
        lines += [f"| {k} | {v} |" for k, v in counts.items()]
        lines += ["", f"Coverage verdict: **{verdict['status']}**.",
                  f"Compiled coverage: {verdict['compiled_units']}/{len(jobs)} "
                  f"({100*verdict['compiled_units']/len(jobs):.1f}%).",
                  "**Full game build: NOT VERIFIED.**",
                  "Missing generated inputs are blocked, not passes.",
                  f"Partial link: {partial['status']} ({partial['count']} compiled objects).",
                  "Asset compilation, final executable link and device execution remain outside this census."]
        if partial["status"] == "ok":
            lines += [f"Unresolved references in partial object: {len(partial['unresolved_partial_only'])}; "
                      f"linker-script names: {len(partial['linker_script_names'])}. These are not full-link errors."]
        else:
            print("Partial link diagnostic:", partial.get("diagnostic", ""), flush=True)
        errors = [r for r in results if r["status"] in
                  ("error", "timeout", "missing-other-include")]
        for result in errors[:25]:
            lines += ["", f"- {result['source']}: {result['status']} ({result['stage']})"]
            print(f"\n{result['source']}: {result['status']}\n{result['diagnostic'][:1800]}",
                  flush=True)
        if len(errors) > 25:
            lines += ["", f"{len(errors)-25} additional failures: see JSON report."]
        summary = "\n".join(lines)+"\n"
        print(summary, flush=True)
        if os.environ.get("GITHUB_STEP_SUMMARY"):
            with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as f:
                f.write(summary)
        if verdict["status"] == "blocked-generated-input" and os.environ.get("GITHUB_ACTIONS") == "true":
            print("::warning title=Partial census, full build not verified::"
                  f"{verdict['blocked_generated_units']} of {len(jobs)} units require real generated inputs.",
                  flush=True)
        return census_exit(verdict, a.diagnostic_only)

if __name__ == "__main__":
    raise SystemExit(main())
