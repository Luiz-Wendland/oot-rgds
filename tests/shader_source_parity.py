#!/usr/bin/env python3
"""Compile the frozen pre-extraction generator as an independent oracle.
The baseline is public project-owned renderer source, not donor game data.
An ordinary clone contains the commit; shallow CI explicitly fetches it.
"""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BASELINE = "0330e221fa0593c9c4409f3602e3d77121cb3ae8"
def extract(source, start, end):
    a = source.index(start)
    return source[a:source.index(end, a)]

def main():
    try:
        old = subprocess.check_output(
            ["git", "show", BASELINE + ":port/gfx_rgds_gles.c"], cwd=ROOT, text=True)
    except subprocess.CalledProcessError:
        raise SystemExit("Missing frozen shader baseline; git fetch --no-tags --depth=1 origin " + BASELINE)
    flags = extract(old, "/* Internal variant only; never set by the donor shader ABI. */", "enum GpuProbe")
    generator = extract(old, "static const char *vsrc=", "#ifdef RGDS_HOST_SHADER_AUDIT")
    reference = '#include "gfx_rgds_gles.h"\n#include <stdio.h>\n#include <stdarg.h>\n'
    reference += flags
    reference += 'static int fail(const char *message,...){(void)message;return 0;}\n'
    reference += generator
    reference += '''
const char *baseline_vertex_source(void){return vsrc;}
int baseline_fragment_source(char *b,size_t cap,uint64_t key,uint32_t flags){return frag_src(b,cap,key,flags);}
unsigned baseline_late_tex_mask(uint64_t key,uint32_t flags){return cc9_late_tex_mask(key,flags);}
'''
    make = (ROOT / "Makefile").read_text()
    reference_switches = sorted(set(re.findall(r"-DRGDS_P2_\w+=0\b", make)))
    assert reference_switches, "missing reference switches"
    with tempfile.TemporaryDirectory(prefix="rgds-shader-parity-") as tmp:
        path = Path(tmp)
        (path / "baseline.c").write_text(reference)
        for label, switches in (("optimized", []), ("reference", reference_switches)):
            binary = path / ("parity-" + label)
            cmd = shlex.split(os.environ.get("CC", "cc")) + [
                "-std=c11", "-O2", "-g", "-Wall", "-Wextra", "-Werror",
                "-fsanitize=undefined", "-fno-sanitize-recover=undefined",
                "-Icontracts", "-Iport", *switches, str(path / "baseline.c"),
                "port/rgds_shader_source.c", "tests/shader_source_fixture.c",
                "-o", str(binary)]
            subprocess.run(cmd, cwd=ROOT, check=True)
            print("Shader source parity:", label, flush=True)
            subprocess.run([str(binary)], cwd=ROOT, check=True)

if __name__ == "__main__":
    main()
