#!/usr/bin/env python3
"""P3 exact shader/texture host gate (no Makefile edits required).

Runs the frozen-source parity oracle, pure-C exact emitter and texture
constancy fixtures (default, byte-textures-off and CC9-off builds), then
validates selected generated GLSL with glslang and compares baseline vs
exact profile on Mesa/llvmpipe GLES3, including a test-only cw=0/NaN
vertex path. Host evidence only; never a Mali/FPS claim.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CC = os.environ.get("CC", "cc").split()
WARN = ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror"]
SAN = ["-fsanitize=undefined", "-fno-sanitize-recover=undefined"]
INC = ["-Icontracts", "-Iport"]

def run(cmd, **kw):
    print("+", " ".join(str(x) for x in cmd), flush=True)
    return subprocess.run([str(x) for x in cmd], cwd=ROOT, check=True, **kw)

def main():
    tmp = Path(tempfile.mkdtemp(prefix="rgds-p3-shaders-"))
    try:
        run([sys.executable, "tests/shader_source_parity.py"])

        # Pure host fixtures: default and reference build switches.
        for label, defs in (
            ("default", []),
            ("byte-textures-off", ["-DRGDS_P2_BYTE_TEXTURES=0"]),
            ("cc9-specialize-off", ["-DRGDS_P2_CC9_SPECIALIZE=0"]),
        ):
            exe = tmp / ("shader_exact_" + label)
            run(CC + WARN + INC + defs + SAN +
                ["port/rgds_shader_source.c", "tests/shader_exact_fixture.c", "-o", exe])
            run([exe])

        exe = tmp / "texture_constant_fixture"
        run(CC + WARN + INC + SAN +
            ["port/rgds_texture_resources.c", "tests/texture_constant_fixture.c", "-o", exe])
        run([exe])

        exe = tmp / "texture_resources_fixture"
        run(CC + WARN + INC + SAN +
            ["port/rgds_texture_resources.c", "tests/texture_resources_fixture.c", "-o", exe])
        run([exe])

        gen = tmp / "shader_exact_gen"
        run(CC + WARN + INC + SAN +
            ["port/rgds_shader_source.c", "tests/shader_exact_gen.c", "-o", gen])

        cases = [
            ("A_point", "e000e00010002000", "000a0008", "base", 0),
            ("A_point", "e000e00010002000", "000a0008", "point", 1),
            ("A_point", "e000e00010002000", "000a0008", "all", 3),
            ("A_clamp_kept", "e000e00010002000", "000a0008", "final", 2),
            ("B_point", "e000e00080002b23", "00da0019", "base", 0),
            ("B_point", "e000e00080002b23", "00da0019", "point", 1),
            ("final_80008000", "e000e00080008000", "00120001", "base", 0),
            ("final_80008000", "e000e00080008000", "00120001", "final", 2),
            ("final_08020802", "e000e00008020802", "00d20209", "base", 0),
            ("final_08020802", "e000e00008020802", "00d20209", "final", 2),
            ("shade_final", "6066606660666066", "00120001", "base", 0),
            ("shade_final", "6066606660666066", "00120001", "final", 2),
        ]
        files = {}
        glslang = shutil.which("glslangValidator")
        for case, key, flags, variant, exact in cases:
            out = tmp / f"{case}_{variant}.frag"
            run([gen, key, flags, str(exact), out])
            files[(case, variant)] = out
            if glslang:
                run([glslang, "-S", "frag", out], stdout=subprocess.DEVNULL)
        if not glslang:
            print("NOTE: glslangValidator unavailable; GLSL validation skipped", flush=True)

        # Kept-clamp source must stay byte-identical for the final-only bit.
        if files[("A_clamp_kept", "final")].read_bytes() != files[("A_point", "base")].read_bytes():
            raise SystemExit("FAIL: clamp-kept mutation changed source")

        gl = tmp / "shader_exact_gl_fixture"
        run(CC + WARN + ["tests/shader_exact_gl_fixture.c", "-lEGL", "-lGLESv2", "-o", gl])
        env = os.environ.copy()
        if Path("/usr/share/glvnd/egl_vendor.d/50_mesa.json").exists():
            env.setdefault("__EGL_VENDOR_LIBRARY_FILENAMES",
                           "/usr/share/glvnd/egl_vendor.d/50_mesa.json")
        env.setdefault("EGL_PLATFORM", "surfaceless")
        env.setdefault("LIBGL_ALWAYS_SOFTWARE", "1")

        def diff(case_a, var_a, case_b, var_b, trials, seed, nan=0):
            a = files[(case_a, var_a)]
            b = files[(case_b, var_b)]
            out = subprocess.run(
                [str(gl), str(a), str(b), str(trials), hex(seed), str(nan)],
                cwd=ROOT, env=env, check=True, capture_output=True, text=True)
            line = out.stdout.strip()
            print("GL diff:", line, flush=True)
            if "mismatch_trials=0" not in line or "glerr=0x0" not in line:
                raise SystemExit("FAIL: GL differential mismatch: " + line)

        diff("A_point", "base", "A_point", "point", 6, 0x5a17, 0)
        diff("A_point", "base", "A_point", "all", 4, 0xa11, 0)
        diff("B_point", "base", "B_point", "point", 4, 0xb22, 0)
        diff("final_80008000", "base", "final_80008000", "final", 6, 0xc33, 0)
        diff("final_08020802", "base", "final_08020802", "final", 4, 0xd44, 0)
        diff("shade_final", "base", "shade_final", "final", 4, 0xe55, 0)
        # Premise failure: test-only VS forces cw=0, colw/tcw=0 -> NaN shade/uv.
        diff("shade_final", "base", "shade_final", "final", 4, 0xf66, 1)

        print("PASS: P3 exact shader source/fixture/GLSL/llvmpipe differential gate")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

if __name__ == "__main__":
    main()
