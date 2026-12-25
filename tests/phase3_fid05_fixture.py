#!/usr/bin/env python3
"""Offline FID-05 CI 5->8 decode fixture.

Compiles a host fixture against the real port/rgds_texture_key.h helper and
exhaustively checks every 5-bit component level (0..31), both alpha values,
all 65,536 RGBA5551 palette codes and all 65,536 IA16 codes. Also verifies the
donor renderer calls the shared helper and that the collision fixture uses the
same bit-replication oracle.
"""
from pathlib import Path
import os
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
DONOR = ROOT / "donor"
BUILD = ROOT / "build"


def require(ok, message):
    if not ok:
        print(f"FAIL FID-05: {message}", file=sys.stderr)
        raise SystemExit(1)


def main():
    key = (ROOT / "port/rgds_texture_key.h").read_text(encoding="utf-8")
    gfx = (DONOR / "port/src/gfx/gfx_pc.c").read_text(encoding="utf-8")
    collision = (ROOT / "tests/donor_renderer_fixture.c").read_text(encoding="utf-8")

    require("rgba[0] = (uint8_t)((r << 3) | (r >> 2));" in key and
            "rgba[1] = (uint8_t)((g << 3) | (g >> 2));" in key and
            "rgba[2] = (uint8_t)((b << 3) | (b >> 2));" in key,
            "experimental CI decode is not bit replication")
    require("rgba[3] = (value & 1u) ? 255u : 0u;" in key,
            "CI alpha decode changed")
    require("rgds_texture_decode_ci(rgba32_buf + 4*i" in gfx and
            gfx.count("rgds_texture_decode_ci(") == 2 and
            "decode_ci_color" not in gfx,
            "donor CI4/CI8 decode no longer routes through the shared helper")
    require("static unsigned expand_collision5(unsigned v){return (v<<3)|(v>>2);}" in collision,
            "donor_renderer_fixture collision oracle does not match bit replication")

    cc = os.environ.get("CC", "cc")
    BUILD.mkdir(exist_ok=True)
    exe = BUILD / "phase3_fid05_fixture"
    flags = [
        "-std=gnu11", "-O2", "-g", "-Wall", "-Wextra", "-Werror",
        "-Wno-builtin-declaration-mismatch",
        "-include", str(ROOT / "port/native_platform_abi.h"),
        "-I" + str(ROOT / "port/abi"),
        "-I" + str(ROOT / "port/abi/freestanding"),
        "-I" + str(ROOT / "port"),
        "-I" + str(DONOR / "port/src/gfx"),
        "-I" + str(DONOR / "include"),
        "-DPORT_RGDS_NATIVE", "-D_LANGUAGE_C", "-DF3DEX_GBI_2",
        str(ROOT / "tests/phase3_fid05_ci_decode_fixture.c"), "-o", str(exe),
    ]
    subprocess.run([cc, *flags], check=True)
    result = subprocess.run([str(exe)], check=True, text=True, capture_output=True)
    print(result.stdout.strip())
    print("PASS: FID-05 offline exhaustive CI decode and collision oracle parity")


if __name__ == "__main__":
    main()
