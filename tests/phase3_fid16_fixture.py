#!/usr/bin/env python3
"""Offline FID-16 (E + F) regression fixture.

Checks the pinned donor sources for the two deterministic fixes and compiles a
host C fixture against the actual donor buffer definitions and bounds helper.
This does not execute OoT, use a ROM, touch a GPU, read back frames, or force a
canonical replay.
"""
from pathlib import Path
import os
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
DONOR = ROOT / "donor"
BUILD = ROOT / "build"


def read(path):
    return path.read_text(encoding="utf-8")


def require(ok, message):
    if not ok:
        print(f"FAIL FID-16: {message}", file=sys.stderr)
        raise SystemExit(1)


def check_sources():
    header = DONOR / "include/fid16_safety.h"
    zplay = read(DONOR / "src/code/z_play.c")
    zkankyo = read(DONOR / "src/code/z_kankyo.c")
    zlights = read(DONOR / "src/code/z_lights.c")
    zbuf = read(DONOR / "src/buffers/zbuffer.c")
    donor_buffers = read(DONOR / "include/buffers.h")
    abi_buffers = read(ROOT / "port/abi/buffers.h")
    gfx_pc = read(DONOR / "port/src/gfx/gfx_pc.c")

    require(header.is_file(), "shared bounds helper donor/include/fid16_safety.h missing")
    helper = read(header)
    require("rgds_fid16_clamp_x" in helper and "rgds_fid16_clamp_y" in helper and
            "rgds_fid16_read_zbuf" in helper, "bounds helper incomplete")

    require(re.search(r"u16\s+gPauseBgFrameBuffer\[SCREEN_HEIGHT\]\[SCREEN_WIDTH\]", zbuf),
            "gPauseBgFrameBuffer definition missing in donor zbuffer.c")
    require(re.search(r"u16\s+gZBuffer\[SCREEN_HEIGHT\]\[SCREEN_WIDTH\]", zbuf),
            "gZBuffer definition missing in donor zbuffer.c")
    require("extern u16 gPauseBgFrameBuffer[SCREEN_HEIGHT][SCREEN_WIDTH];" in donor_buffers,
            "donor buffers.h declaration missing")
    require("extern u16 gPauseBgFrameBuffer[SCREEN_HEIGHT][SCREEN_WIDTH];" in abi_buffers,
            "native port ABI buffers.h declaration missing")

    # Pause/transition capture must use the separate buffer, never gZBuffer.
    require("this->pauseBgPreRender.fbufSave = (u16*)gPauseBgFrameBuffer;" in zplay,
            "pause fbufSave is not assigned to gPauseBgFrameBuffer")
    require("gTransitionTile.zBuffer = (u16*)gPauseBgFrameBuffer;" in zplay,
            "transition tile source is not assigned to gPauseBgFrameBuffer")
    require(not re.search(r"(?:fbufSave|zBuffer)\s*=\s*\(?u16\s*\*?\)?\s*gZBuffer", zplay),
            "z_play.c still aliases a capture pointer to gZBuffer")
    require("PortRgds_RequestFrame5551(this->pauseBgPreRender.fbufSave);" in zplay,
            "native pause/transition capture ABI call changed")
    require("Port3ds_CaptureFrame5551(this->pauseBgPreRender.fbufSave);" in zplay,
            "3DS pause/transition capture ABI call changed")
    require("PreRender_RestoreFramebuffer(&this->pauseBgPreRender, &gfxP);" in zplay,
            "pause restore path missing")
    require(not re.search(r"Port(?:Rgds_RequestFrame5551|3ds_CaptureFrame5551)\s*\(\s*gZBuffer", zplay),
            "capture request targets gZBuffer")
    require("gZBuffer" not in gfx_pc, "renderer unexpectedly writes/uses gZBuffer directly")

    # Bounds clamp before native gZBuffer reads; 3DS path still PortZBuf_Read.
    require('#include "fid16_safety.h"' in zkankyo and '#include "fid16_safety.h"' in zlights,
            "missing bounds helper include")
    require("rgds_fid16_read_zbuf(gZBuffer, x, y)" in zkankyo,
            "Environment_GetPixelDepth native read does not use bounds helper")
    require("sSunDepthTestX = 0;" in zkankyo and "sSunDepthTestY = 0;" in zkankyo,
            "sSunDepthTestX/Y explicit boot initialization missing")
    require("gZBuffer[y][x]" not in zkankyo, "z_kankyo.c still indexes gZBuffer without bounds helper")
    require("rgds_fid16_read_zbuf(gZBuffer," in zlights,
            "Lights_GlowCheck native read does not use bounds helper")
    require("gZBuffer[" not in zlights, "z_lights.c still indexes gZBuffer directly")
    for name, text in (("z_kankyo.c", zkankyo), ("z_lights.c", zlights)):
        require("Port3ds_GetDepth" not in text and "ensure_canonical" not in text and
                "capture_depth" not in text, f"{name} introduced full-frame readback/canonical replay")
        require("PortZBuf_Read" in text and "#ifdef __3DS__" in text,
                f"{name} 3DS depth path changed unexpectedly")
    require("if (wZ < (Environment_ZBufValToFixedPoint(zBuf) >> 3))" in zlights,
            "glow comparison formula changed")
    require("Environment_ZBufValToFixedPoint" in zkankyo,
            "sun depth formula helper missing")


def compile_and_run():
    cc = os.environ.get("CC", "cc")
    BUILD.mkdir(exist_ok=True)
    obj = BUILD / "phase3_fid16_zbuffer.o"
    exe = BUILD / "phase3_fid16_fixture"
    gcc_include = subprocess.check_output([cc, "-print-file-name=include"], text=True).strip()
    donor_flags = [
        "-std=gnu11", "-O0", "-g", "-nostdinc", "-isystem", gcc_include,
        "-include", str(ROOT / "port/native_platform_abi.h"),
        "-I" + str(ROOT / "port/abi"),
        "-I" + str(ROOT / "port/abi/freestanding"),
        "-I" + str(DONOR / "port/src/gfx"),
        "-I" + str(DONOR / "include"),
        "-I" + str(DONOR / "include/libc"),
        "-I" + str(DONOR / "include/audio"),
        "-I" + str(DONOR / "src"),
        "-I" + str(ROOT / "port"),
        "-DPORT_RGDS_NATIVE", "-D_LANGUAGE_C", "-DF3DEX_GBI_2",
        "-DCOMPILER_GCC", "-DNON_MATCHING", "-DAVOID_UB",
        "-DPLATFORM_N64=1", "-DPLATFORM_GC=0", "-DPLATFORM_IQUE=0",
        "-DOOT_VERSION=NTSC_1_0", "-DOOT_REVISION=0", "-DOOT_REGION=REGION_US",
        "-DLIBULTRA_VERSION=LIBULTRA_VERSION_I", "-DLIBULTRA_PATCH=1",
        "-DDEBUG_FEATURES=0", "-D_MIPS_SZINT=32", "-D_MIPS_SZLONG=64", "-D_MIPS_SZPTR=64",
        "-Wno-builtin-declaration-mismatch",
    ]
    subprocess.run([cc, *donor_flags, "-c", str(DONOR / "src/buffers/zbuffer.c"), "-o", str(obj)], check=True)
    fixture_flags = [
        "-std=c11", "-O0", "-g", "-Wall", "-Wextra", "-Werror",
        "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
        "-I" + str(DONOR / "include"),
        str(ROOT / "tests/phase3_fid16_gzbuffer_fixture.c"), str(obj), "-o", str(exe),
    ]
    subprocess.run([cc, *fixture_flags], check=True)
    result = subprocess.run([str(exe)], check=True, text=True, capture_output=True)
    print(result.stdout.strip())


def main():
    check_sources()
    compile_and_run()
    print("PASS: FID-16 E+F offline checks (separate 153600-byte pause buffer, bounded gZBuffer reads, no full readback/replay)")


if __name__ == "__main__":
    main()
