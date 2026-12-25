#!/usr/bin/env python3
"""Representative mutation test runner for Phase III offline fidelity tests.

Copies only source/fixture trees into a temporary hardlinked workspace under
build/, applies one deliberate production mutation at a time to the copy,
runs the corresponding test expecting failure (mutant killed), restores the
pristine bytes, and never touches the original worktree or donor files.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COPY_DIRS = ["port", "tests", "contracts", "tools"]
DONOR_SUBDIRS = ["include", "src", "port"]

TEXTURE_CONST_CMD = (
    "mkdir -p build && cc -std=c11 -O2 -g -Wall -Wextra -Werror -Icontracts -Iport "
    "tests/texture_constant_fixture.c port/rgds_texture_resources.c -lm -o build/mut_texture_const "
    "&& ./build/mut_texture_const"
)
ALPHA_CMD = (
    "mkdir -p build && cc -std=c11 -O2 -g -Wall -Wextra -Werror -Icontracts -Iport "
    "-fsanitize=undefined -fno-sanitize-recover=undefined tests/alpha_proof_fixture.c -lm "
    "-o build/mut_alpha && ./build/mut_alpha"
)
MKEY_CMD = (
    "mkdir -p build && cc -std=c11 -O2 -g -Wall -Wextra -Werror -D_LANGUAGE_C "
    "-Icontracts -Iport -Idonor/port/src/gfx -Idonor/include "
    "-fsanitize=undefined -fno-sanitize-recover=undefined port/rgds_shader_source.c "
    "tests/material_key_fixture.c -lm -o build/mut_mkey && ./build/mut_mkey"
)
REPLAY_CMD = (
    "mkdir -p build && cc -std=c11 -O2 -g -Wall -Wextra -Werror -Icontracts -Iport "
    "port/rgds_replay_record.c tests/replay_record_fixture.c -lm -o build/mut_replay "
    "&& ./build/mut_replay"
)
COMPOSITOR_CMD = (
    "mkdir -p build && cc -std=c11 -O2 -g -Wall -Wextra -Werror -Icontracts -Iport "
    "port/rgds_compositor.c port/dobra_frame.c tests/compositor_fixture.c -lm -o build/mut_comp "
    "&& ./build/mut_comp"
)
CLOCK_CMD = (
    "mkdir -p build && cc -std=c11 -O2 -g -Wall -Wextra -Werror -Iport -Icontracts "
    "port/frame_clock.c tests/clock_fixture.c -lm -o build/mut_clock && ./build/mut_clock"
)
SETTINGS_CMD = (
    "mkdir -p build && cc -std=c11 -O2 -g -Wall -Wextra -Werror -DRGDS_SETTINGS_TESTING -Iport "
    "port/rgds_settings.c port/rgds_settings_store.c tests/rgds_settings_store_fixture.c "
    "-o build/mut_setstore && ./build/mut_setstore"
)


def py(*args):
    return [sys.executable, *args]


MUTANTS = [
    {
        "name": "byte_textures_off",
        "file": "port/gfx_rgds_gles.h",
        "old": "#define RGDS_P2_BYTE_TEXTURES 1",
        "new": "#define RGDS_P2_BYTE_TEXTURES 0",
        "cmd": TEXTURE_CONST_CMD,
        "justification": "Experimental byte texture flag off must kill CC9 constant-filter bypass expectations.",
    },
    {
        "name": "fid16_clamp_x_removed",
        "file": "donor/include/fid16_safety.h",
        "old": "static int rgds_fid16_clamp_x(int x) {\n    if (x < 0) {\n        return 0;\n    }",
        "new": "static int rgds_fid16_clamp_x(int x) {\n    if (0) {\n        return 0;\n    }",
        "cmd": py("tests/phase3_fid16_fixture.py"),
        "justification": "Removing FID-16 lower-X clamp must be killed by bounded gZBuffer fixture.",
    },
    {
        "name": "alpha_proof_lt_to_le",
        "file": "port/rgds_alpha_proof.h",
        "old": "return raw>=0&&(unsigned)(raw>255?255:raw)<ref;",
        "new": "return raw>=0&&(unsigned)(raw>255?255:raw)<=ref;",
        "cmd": ALPHA_CMD,
        "justification": "Off-by-one threshold comparison must break conservative alpha proof fixture.",
    },
    {
        "name": "alpha_proof_drop_pattern_exclusion",
        "file": "port/rgds_alpha_proof.h",
        "old": "        RGDS_SHADER_OPT_ALPHA_PATTERN|RGDS_SHADER_OPT_COPY_ALPHA|RGDS_SHADER_OPT_DECAL_COMPARE|",
        "new": "        RGDS_SHADER_OPT_COPY_ALPHA|RGDS_SHADER_OPT_DECAL_COMPARE|",
        "cmd": ALPHA_CMD,
        "justification": "Allowing pass proof under ordered alpha dither must be rejected as unsafe.",
    },
    {
        "name": "material_key_no_normalize",
        "file": "port/rgds_material_key_lab.h",
        "old": "            if(cc9_product_elided(a,b,cr)){",
        "new": "            if(0&&cc9_product_elided(a,b,cr)){",
        "cmd": MKEY_CMD,
        "justification": "Disabling source-key A/B/C normalization must be killed by material key fixture.",
    },
    {
        "name": "replay_elide_empty_scissor_off",
        "file": "port/rgds_replay_record.c",
        "old": "if(RGDS_P2_ELIDE_EMPTY_SCISSOR&&empty_record_scissor(b))return SKIP_EMPTY_SCISSOR;",
        "new": "if(0&&empty_record_scissor(b))return SKIP_EMPTY_SCISSOR;",
        "cmd": REPLAY_CMD,
        "justification": "Disabling proven empty-scissor elision must break replay record skip census.",
    },
    {
        "name": "replay_elide_const_alpha_off",
        "file": "port/rgds_replay_record.c",
        "old": "if(RGDS_P2_ELIDE_CONST_ALPHA&&rgds_alpha_proven_reject(b->program->key,b->program->flags,&b->cc))return SKIP_CONST_ALPHA;",
        "new": "if(0&&rgds_alpha_proven_reject(b->program->key,b->program->flags,&b->cc))return SKIP_CONST_ALPHA;",
        "cmd": py("tools/phase3/golden_hashes.py", "--check"),
        "justification": "Disabling proven constant-alpha elision must change replay_record golden state/skip hash.",
    },
    {
        "name": "texture_const_rescan_broken",
        "file": "port/rgds_texture_resources.c",
        "old": "if(memcmp(rgba+4u*i,rgba,4u)!=0)return 0;",
        "new": "if(memcmp(rgba+4u*i,rgba,4u)!=0)continue;",
        "cmd": TEXTURE_CONST_CMD,
        "justification": "Stale constant detection across content mutation must be killed by const fixture.",
    },
    {
        "name": "settings_default_volume_changed",
        "file": "port/rgds_settings.c",
        "old": "[RGDS_VOL_MASTER]=100",
        "new": "[RGDS_VOL_MASTER]=50",
        "cmd": SETTINGS_CMD,
        "justification": "Changing fresh-install volume default must be killed by settings store fixture.",
    },
    {
        "name": "fid05_decode_floor",
        "file": "port/rgds_texture_key.h",
        "old": "rgba[0] = (uint8_t)((r << 3) | (r >> 2));",
        "new": "rgba[0] = (uint8_t)((r * 255u) / 31u);",
        "cmd": py("tests/phase3_fid05_fixture.py"),
        "justification": "Reverting CI 5->8 red channel to floor division must be killed by FID-05 fixture.",
    },
    {
        "name": "compositor_dirty_span_full_upload",
        "file": "port/rgds_compositor.c",
        "old": "        while(first<end&&!memcmp(rgba+(size_t)first*stride,\n            c->bottom_shadow+(size_t)first*stride,stride))first++;",
        "new": "        while(0&&first<end&&!memcmp(rgba+(size_t)first*stride,\n            c->bottom_shadow+(size_t)first*stride,stride))first++;",
        "cmd": COMPOSITOR_CMD,
        "justification": "Disabling dirty-row scan must force full upload and fail exact partial upload fixture.",
    },
    {
        "name": "settings_p3_native_default_off",
        "file": "port/rgds_settings.c",
        "old": "        s->value[RGDS_RESOLUTION]=3;",
        "new": "        s->value[RGDS_RESOLUTION]=1;",
        "cmd": py("tools/phase3/golden_hashes.py", "--check"),
        "justification": "NATIVE 1024 fresh-install default mutation must change settings_profiles_clock golden state.",
    },
    {
        "name": "clock_resume_no_reset",
        "file": "port/frame_clock.c",
        "old": "void rgds_frame_clock_resume(struct RgdsFrameClock *c,uint64_t now){\n    c->resume_at_ns=now;c->half_cadence=0;\n    reset_presentation_history(c);\n}",
        "new": "void rgds_frame_clock_resume(struct RgdsFrameClock *c,uint64_t now){\n    c->resume_at_ns=now;c->half_cadence=0;\n}",
        "cmd": CLOCK_CMD,
        "justification": "Resume without re-anchoring presentation history must fail clock fixture.",
    },
]


def link_tree(src: Path, dst: Path):
    dst.mkdir(parents=True, exist_ok=True)
    for dirpath, dirnames, filenames in os.walk(src):
        if ".git" in dirnames or "build" in dirnames:
            dirnames[:] = [d for d in dirnames if d not in (".git", "build")]
        rel = Path(dirpath).relative_to(src)
        outdir = dst / rel
        outdir.mkdir(parents=True, exist_ok=True)
        for name in filenames:
            s = Path(dirpath) / name
            d = outdir / name
            if s.is_symlink():
                if not d.exists():
                    os.symlink(os.readlink(s), d)
                continue
            try:
                os.link(s, d)
            except OSError:
                shutil.copy2(s, d)


def stage_workspace(root: Path):
    for d in COPY_DIRS:
        shutil.copytree(ROOT / d, root / d, symlinks=True)
    (root / "build").mkdir(exist_ok=True)
    donor = (ROOT / "donor").resolve()
    if not donor.is_dir():
        raise RuntimeError(f"donor directory unavailable: {donor}")
    for sub in DONOR_SUBDIRS:
        link_tree(donor / sub, root / "donor" / sub)


def write_replaced(path: Path, text: str):
    # Always unlink first: donor files are hardlinked into the temp workspace.
    if path.exists():
        path.unlink()
    path.write_text(text, encoding="utf-8")


def run_test(root: Path, cmd, timeout=240):
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
    if isinstance(cmd, str):
        argv = ["bash", "-c", cmd]
    else:
        argv = list(cmd)
    try:
        p = subprocess.run(argv, cwd=root, text=True, capture_output=True,
                           timeout=timeout, env=env)
        return p.returncode, p.stdout, p.stderr, False
    except subprocess.TimeoutExpired as exc:
        return 124, exc.stdout or "", exc.stderr or "", True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--json-out", help="write machine-readable results")
    ap.add_argument("--only", help="run only mutants matching substring")
    args = ap.parse_args()
    (ROOT / "build").mkdir(exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="phase3-mutation-", dir=ROOT / "build"))
    # Safety: hash original mutated targets before/after.
    original_hashes = {}
    for m in MUTANTS:
        p = ROOT / m["file"]
        original_hashes[m["file"]] = hashlib.sha256(p.read_bytes()).hexdigest() if p.exists() else None
    results = []
    try:
        stage_workspace(tmp)
        selected = [m for m in MUTANTS if not args.only or args.only in m["name"]]
        # 1. Baseline: each test must pass on pristine workspace.
        cache = {}
        for m in selected:
            key = m["cmd"] if isinstance(m["cmd"], str) else tuple(m["cmd"])
            if key in cache:
                continue
            rc, out, err, _ = run_test(tmp, m["cmd"])
            if rc != 0:
                raise RuntimeError(f"baseline test failed for {m['name']}: rc={rc}\n{out}\n{err}")
            cache[key] = True
            print(f"BASELINE PASS {m['name']}")
        # 2. Mutants in isolated temp copies.
        for m in selected:
            target = tmp / m["file"]
            assert target.is_file(), f"missing mutation target {m['file']}"
            orig = target.read_text(encoding="utf-8")
            count = orig.count(m["old"])
            if count != 1:
                raise RuntimeError(f"mutation {m['name']}: pattern count={count} in {m['file']}")
            mutated = orig.replace(m["old"], m["new"], 1)
            write_replaced(target, mutated)
            try:
                rc, out, err, timed_out = run_test(tmp, m["cmd"])
            finally:
                write_replaced(target, orig)
                assert target.read_text(encoding="utf-8") == orig
            killed = rc != 0 or timed_out
            status = "KILLED" if killed else "SURVIVED"
            tail = (err or out).strip().splitlines()[-3:]
            results.append({
                "name": m["name"], "file": m["file"], "status": status,
                "rc": rc, "timeout": timed_out, "justification": m["justification"],
                "evidence_tail": tail,
            })
            print(f"MUTANT {m['name']} {status} rc={rc} timeout={timed_out} file={m['file']}")
            if tail:
                print("  evidence: " + " | ".join(tail)[-400:])
        # Safety verify originals untouched.
        for f, h in original_hashes.items():
            now = hashlib.sha256((ROOT / f).read_bytes()).hexdigest() if (ROOT / f).exists() else None
            assert now == h, f"original file changed: {f}"
        killed_n = sum(r["status"] == "KILLED" for r in results)
        survived_n = sum(r["status"] == "SURVIVED" for r in results)
        print(f"SUMMARY mutation_check: total={len(results)} killed={killed_n} survived={survived_n}")
        if args.json_out:
            Path(args.json_out).write_text(json.dumps({
                "total": len(results), "killed": killed_n, "survived": survived_n,
                "mutants": results,
            }, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        return 0 if survived_n == 0 else 1
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
