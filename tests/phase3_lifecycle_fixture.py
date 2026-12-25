#!/usr/bin/env python3
"""Phase III lifecycle fixture: reinit, discard, close, resume and simulated
context loss across platform_identity, clock, platform_lifecycle, p3_profile,
rgds_settings, p3_diag and render_targets/compositor/texture/replay owners.
Also runs the existing deterministic host fixtures for the same subsystems.
No ROM, GPU hardware or physical session.
"""
from __future__ import annotations
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"


def run(cmd, cwd=ROOT, env=None, timeout=240):
    e = dict(os.environ)
    if env:
        e.update(env)
    p = subprocess.run(cmd, cwd=cwd, env=e, text=True, capture_output=True, timeout=timeout)
    if p.returncode != 0:
        raise AssertionError(f"command failed rc={p.returncode}: {cmd}\n{p.stdout}\n{p.stderr}")
    return p


def ensure_binary(target):
    path = ROOT / "build" / target
    if not path.is_file():
        run(["make", f"build/{target}"], timeout=300)
    assert path.is_file(), f"missing {path}"


def compile_lifecycle():
    BUILD.mkdir(exist_ok=True)
    cc = os.environ.get("CC", "cc")
    obj = BUILD / "phase3_lifecycle_p3_diag.o"
    # p3_diag.c has a pre-existing GCC 16 format-truncation warning; compiled
    # as its own object with that warning non-fatal while every other file
    # and the fixture stay -Wall -Wextra -Werror.
    run([cc, "-std=c11", "-O2", "-g", "-Wall", "-Wextra", "-Werror",
         "-Wno-format-truncation", "-I" + str(ROOT / "contracts"), "-I" + str(ROOT / "port"),
         "-c", str(ROOT / "port/p3_diag.c"), "-o", str(obj)])
    sources = [
        "port/platform_identity.c", "port/platform_lifecycle.c", "port/frame_clock.c",
        "port/p3_profile.c", "port/rgds_settings.c", "port/rgds_settings_store.c",
        "port/rgds_render_targets.c", "port/rgds_compositor.c", "port/dobra_frame.c",
        "port/rgds_texture_resources.c", "port/rgds_replay_record.c",
    ]
    exe = BUILD / "phase3_lifecycle_fixture"
    run([cc, "-std=c11", "-O2", "-g", "-Wall", "-Wextra", "-Werror",
         "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
         "-I" + str(ROOT / "contracts"), "-I" + str(ROOT / "port"),
         *[str(ROOT / s) for s in sources], str(ROOT / "tests/phase3_lifecycle_fixture.c"),
         str(obj), "-lm", "-o", str(exe)])
    return exe


def main():
    exe = compile_lifecycle()
    with tempfile.TemporaryDirectory(prefix="phase3-lifecycle-") as td:
        env = {"ASAN_OPTIONS": "detect_leaks=1:abort_on_error=1",
               "UBSAN_OPTIONS": "halt_on_error=1:print_stacktrace=1"}
        p = run([str(exe), td], env=env)
        assert "PASS: phase3 lifecycle fixture" in p.stdout
        assert "AddressSanitizer" not in p.stderr and "runtime error:" not in p.stderr, p.stderr
        # diag sessions were created and cleaned in temp root; ensure summary files exist.
        assert list((Path(td) / "diag1/logs/diagnostics").glob("session-*/summary.json"))

    # Existing deterministic host fixtures for the same components.
    for target, args in [
        ("platform_identity_fixture", []),
        ("clock_fixture", []),
        ("render_targets_fixture", []),
        ("compositor_fixture", []),
    ]:
        ensure_binary(target)
        p = run([str(BUILD / target), *args])
        assert "PASS" in p.stdout, (target, p.stdout, p.stderr)
    ensure_binary("phase3_fixture")
    p = run([str(BUILD / "phase3_fixture")],
            env={"SDL_VIDEODRIVER": "offscreen", "SDL_AUDIODRIVER": "dummy",
                 "SDL_VIDEO_GL_DRIVER": "libGL.so.1", "EGL_PLATFORM": "surfaceless",
                 "LIBGL_ALWAYS_SOFTWARE": "1"})
    assert "PASS: phase3 suspend/resume" in p.stdout, (p.stdout, p.stderr)

    # Existing p3 profile/launcher/table fixtures (not part of baseline make test).
    for script in ["tests/p3_profiles_module_fixture.py"]:
        p = run([sys.executable, str(ROOT / script)])
        assert "PASS" in p.stdout, (script, p.stdout, p.stderr)

    print("PASS: phase3 lifecycle fixture (reinit/discard/close/resume/context-loss) "
          "+ existing identity/clock/settings/render_targets/compositor/phase3/profile fixtures")


if __name__ == "__main__":
    main()
