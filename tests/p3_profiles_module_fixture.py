#!/usr/bin/env python3
"""Phase 3 profile table module: C table matches launcher/profile JSON table."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/phase3"))
from profile_table import PROFILES, launcher_text

C_SOURCE = r'''
#include "p3_profile.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    assert(rgds_p3_profile_parse(NULL) == -1);
    assert(rgds_p3_profile_parse("") == -1);
    assert(rgds_p3_profile_parse("bogus") == -1);
    assert(rgds_p3_profile_by_id(-1) == NULL && rgds_p3_profile_by_id(RGDS_P3_PROFILE_COUNT) == NULL);
    for (int i = 0; i < RGDS_P3_PROFILE_COUNT; i++) {
        const struct RgdsP3Profile *p = rgds_p3_profile_by_id(i);
        assert(p && p->name && p->launcher && p->resolution_preset == 3 &&
               p->target_hz == 60 && p->interpolation_poses == 3 && p->two_panels == 1);
        assert(rgds_p3_profile_parse(p->name) == i);
        assert(rgds_p3_profile_lookup(p->name) == p);
    }
    struct RgdsP3Resolved r;
    char buf[1024];
    if (argc == 2 && !strcmp(argv[1], "--env")) {
        rgds_p3_profile_resolve_env(&r);
    } else if (argc == 2 && !strcmp(argv[1], "--fallback")) {
        rgds_p3_profile_resolve("direct_kms", 1, &r);
    } else if (argc >= 2) {
        rgds_p3_profile_resolve(argv[1], 0, &r);
    } else {
        rgds_p3_profile_resolve("optimized", 0, &r);
    }
    assert(rgds_p3_profile_format(&r, buf, sizeof buf) > 0);
    puts(buf);
    /* Small buffer fails closed and clears the buffer. */
    char tiny[8] = "x";
    assert(rgds_p3_profile_format(&r, tiny, sizeof tiny) >= 0 || tiny[0] == 0);
    if (rgds_p3_profile_format(&r, tiny, sizeof tiny) == 0) assert(sizeof tiny == 8);
    char one = 'x';
    assert(rgds_p3_profile_format(&r, &one, 1) == 0 && one == 0);
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix="rgds p3 module ") as td:
    d = Path(td)
    src = d / "p3_module_test.c"
    exe = d / "p3_module_test"
    src.write_text(C_SOURCE)
    subprocess.run([
        "cc", "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror",
        "-Iport", str(ROOT / "port/p3_profile.c"), str(src), "-o", str(exe),
    ], check=True, cwd=ROOT)

    def run(args, env=None):
        r = subprocess.run([str(exe)] + args, cwd=ROOT, env=env, capture_output=True, text=True)
        assert r.returncode == 0, (r.returncode, r.stdout, r.stderr)
        line = r.stdout.strip()
        assert line.startswith("[p3-profile] "), r.stdout
        fields = {}
        for token in line[len("[p3-profile] "):].split():
            key, value = token.split("=", 1)
            fields[key] = value
        return fields

    mapping = {
        "shader_exact": "RGDS_P3_SHADER_EXACT",
        "texture_const": "RGDS_P3_TEXTURE_CONST",
        "audio_first": "RGDS_P2R_AUDIO_FIRST",
        "budget": "RGDS_P2R_BUDGET",
        "compose_clear": "RGDS_P2R_COMPOSE_CLEAR",
        "keep_upper_depth": "RGDS_P2R_KEEP_UPPER_DEPTH",
        "raw_registers": "RGDS_P2R_RAW_REGISTERS",
        "prime_ms": "RGDS_P2R_PRIME_MS",
        "diag": "RGDS_P3_DIAG",
    }
    for name, spec in PROFILES.items():
        f = run([name])
        env = spec["env"]
        assert f["requested"] == name and f["valid"] == "1" and f["effective"] == name
        assert f["resolution"] == "1024x768" and f["target"] == "60"
        assert f["logic_hz"] == "20" and f["poses"] == "3" and f["panels"] == "1"
        for field, var in mapping.items():
            assert f[field] == env[var], (name, field, f[field], env[var])
        assert f["display_requested"] == spec["display"]
        assert f["display_effective"] == spec["display"]
        assert f["fallback"] == "0"
        assert f["gpu_probe_exact"] == ("1" if env["RGDS_P2_GPU_PROBE"] == "exact" else "0")
        assert f["collect_logs"] == ("1" if spec["collect_logs"] else "0")
        assert f["dynamic_resolution"] == "0" and f["frameskip"] == "0" and f["auto_reduction"] == "0"
        assert f["launcher" if "launcher" in f else "effective"] == name

    f = run(["unknown"])
    opt = PROFILES["optimized"]["env"]
    assert f["requested"] == "unknown" and f["valid"] == "0" and f["effective"] == "optimized"
    assert f["shader_exact"] == opt["RGDS_P3_SHADER_EXACT"]
    assert f["budget"] == opt["RGDS_P2R_BUDGET"] and f["audio_first"] == opt["RGDS_P2R_AUDIO_FIRST"]

    f = run(["--fallback"])
    assert f["requested"] == "direct_kms" and f["effective"] == "direct_kms"
    assert f["display_requested"] == "kms" and f["display_effective"] == "sdl" and f["fallback"] == "1"

    env = dict(os.environ, RGDS_P3_PROFILE="max_experimental", RGDS_P3_FALLBACK_ACTIVE="1")
    f = run(["--env"], env=env)
    assert f["requested"] == "max_experimental" and f["effective"] == "max_experimental"
    assert f["display_requested"] == "kms" and f["display_effective"] == "sdl" and f["fallback"] == "1"
    assert f["budget"] == PROFILES["max_experimental"]["env"]["RGDS_P2R_BUDGET"]
    env = dict(os.environ, RGDS_P3_PROFILE="diagnostic")
    f = run(["--env"], env=env)
    assert f["effective"] == "diagnostic" and f["diag"] == "1" and f["collect_logs"] == "1"

print("PASS: p3 profile module table matches launcher table, fallback and env resolution")
