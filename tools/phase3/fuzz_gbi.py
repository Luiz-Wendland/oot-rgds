#!/usr/bin/env python3
"""Deterministic GBI/state/texture/replay fuzz harness driver (Phase III).

Generates fixed-seed vector sequences (material flags/keys, shader source,
alpha proof, texture decode, clip/fog/pose boundaries, replay record order),
compiles the host C harness against the real port sources and checks both
C invariants and an independent Python scalar oracle. No ROM, GPU or game
execution is involved. Host/llvmpipe-only properties are C3 evidence.
"""
from __future__ import annotations
import argparse
import math
import os
import random
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# ---- independent constants mirrored from contracts/gfx_cc.h + port headers ----
CCS_0, CCS_1, CCS_TEX0, CCS_TEX1, CCS_TEX0A, CCS_TEX1A, CCS_SHADE, CCS_SHADEA, \
    CCS_PRIM, CCS_PRIMA, CCS_ENV, CCS_ENVA, CCS_LODF, CCS_PRIMLODF, CCS_COMB, CCS_COMBA = range(16)

SHADER_OPT_ALPHA = 1 << 0
SHADER_OPT_FOG = 1 << 1
SHADER_OPT_TEXTURE_EDGE = 1 << 2
SHADER_OPT_TEX0 = 1 << 3
SHADER_OPT_TEX1 = 1 << 4
RGDS_SHADER_OPT_CC8_REFERENCE = 1 << 8
RGDS_SHADER_OPT_KEEP_COLOR = 1 << 5
RGDS_SHADER_OPT_FOG_PRIM = 1 << 6
RGDS_SHADER_OPT_RGB555 = 1 << 7
RGDS_SHADER_OPT_ALPHA_THRESHOLD = 1 << 9
RGDS_SHADER_OPT_COVERAGE32 = 1 << 10
RGDS_SHADER_OPT_ALPHA_DITHER = 1 << 11
RGDS_SHADER_OPT_ALPHA_CVG_ONE = 1 << 12
RGDS_SHADER_OPT_BLEND_FOG_ALPHA = 1 << 13
RGDS_SHADER_OPT_BLEND_FOG_ADD = 1 << 14
RGDS_SHADER_OPT_BLEND_SHADE_ALPHA = 1 << 15
RGDS_SHADER_OPT_DECAL_COMPARE = 1 << 16
RGDS_SHADER_OPT_CC9 = 1 << 17
RGDS_SHADER_OPT_ALPHA_CYCLE0 = 1 << 18
RGDS_SHADER_OPT_AFFINE_UV = 1 << 19
RGDS_SHADER_OPT_BLEND_RDP5 = 1 << 20
RGDS_SHADER_OPT_MID_TEXEL = 1 << 21
RGDS_SHADER_OPT_ALPHA_PATTERN = 1 << 22
RGDS_SHADER_OPT_ALPHA_INVERT = 1 << 23
RGDS_SHADER_OPT_ALPHA_BAYER = 1 << 24
RGDS_SHADER_OPT_FOG_RDP5 = 1 << 25
RGDS_SHADER_OPT_COPY_ALPHA = 1 << 26
RGDS_SHADER_OPT_SHADE_PATTERN = 1 << 27
RGDS_SHADER_OPT_DEPTH_ONLY = 1 << 28
RGDS_SHADER_OPT_PROBE_FLAT_RGB = 1 << 29
RGDS_SHADER_OPT_PROBE_DEC_UNCHECKED = 1 << 30

PROFILE_BASE = RGDS_SHADER_OPT_CC9 | SHADER_OPT_ALPHA | SHADER_OPT_TEX0 | SHADER_OPT_TEX1
PROFILES = [
    PROFILE_BASE,
    PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_ALPHA_CYCLE0,
    PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_COVERAGE32 | RGDS_SHADER_OPT_BLEND_RDP5,
    PROFILE_BASE | RGDS_SHADER_OPT_RGB555 | SHADER_OPT_FOG | RGDS_SHADER_OPT_FOG_RDP5,
    PROFILE_BASE | RGDS_SHADER_OPT_DECAL_COMPARE | RGDS_SHADER_OPT_MID_TEXEL | RGDS_SHADER_OPT_AFFINE_UV,
    PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_PATTERN | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_SHADE_PATTERN,
    PROFILE_BASE | RGDS_SHADER_OPT_DEPTH_ONLY | RGDS_SHADER_OPT_ALPHA_THRESHOLD,
    PROFILE_BASE | RGDS_SHADER_OPT_COPY_ALPHA | RGDS_SHADER_OPT_ALPHA_CYCLE0 | RGDS_SHADER_OPT_ALPHA_THRESHOLD,
    PROFILE_BASE | RGDS_SHADER_OPT_PROBE_FLAT_RGB,
    PROFILE_BASE | RGDS_SHADER_OPT_KEEP_COLOR,
    RGDS_SHADER_OPT_CC8_REFERENCE | SHADER_OPT_TEX0,
    0,
    PROFILE_BASE,
]

# ---- independent Python oracles ----
def src_lane(key: int, cycle: int, ch: int, slot: int) -> int:
    return (key >> (32 * cycle + 16 * ch + 4 * slot)) & 0xF

def cc9_channel(src: int, ch: int) -> int:
    return 1 if (ch or src == CCS_COMBA) else 0

def cc9_inside(r, mul):
    return r[0] >= (-256 if mul else -128) and r[1] <= (255 if mul else 383)

def cc9_range(src, ch, mul, prev):
    if src == CCS_0:
        return (0, 0)
    if src == CCS_1:
        return (-256, -256) if mul else (256, 256)
    if src not in (CCS_COMB, CCS_COMBA):
        return (0, 255)
    r = prev[cc9_channel(src, ch)]
    if cc9_inside(r, mul):
        return r
    return (-256, 255) if mul else (-128, 383)

def cc9_floor_product(n: int) -> int:
    n += 128
    if n >= 0:
        return n // 256
    return -((-n + 255) // 256)

def cc9_product_elided(a, b, cr):
    return a == b or cr == (0, 0)

def cc9_cycle_range(key, cycle, ch, prev):
    a = src_lane(key, cycle, ch, 0)
    b = src_lane(key, cycle, ch, 1)
    c = src_lane(key, cycle, ch, 2)
    d = src_lane(key, cycle, ch, 3)
    ar = cc9_range(a, ch, False, prev)
    br = cc9_range(b, ch, False, prev)
    cr = cc9_range(c, ch, True, prev)
    dr = cc9_range(d, ch, False, prev)
    if cc9_product_elided(a, b, cr):
        return dr
    x = ar[0] - br[1]
    y = ar[1] - br[0]
    ps = (x * cr[0], x * cr[1], y * cr[0], y * cr[1])
    return (cc9_floor_product(min(ps)) + dr[0], cc9_floor_product(max(ps)) + dr[1])

def cc9_lane_sources(key, cycle, ch, prev):
    a = src_lane(key, cycle, ch, 0)
    b = src_lane(key, cycle, ch, 1)
    c = src_lane(key, cycle, ch, 2)
    d = src_lane(key, cycle, ch, 3)
    cr = cc9_range(c, ch, True, prev)
    used = 1 << d
    if not cc9_product_elided(a, b, cr):
        used |= (1 << a) | (1 << b) | (1 << c)
    return used

def tex_sources(mask):
    return (1 if mask & ((1 << CCS_TEX0) | (1 << CCS_TEX0A)) else 0) | \
           (2 if mask & ((1 << CCS_TEX1) | (1 << CCS_TEX1A)) else 0)

def normalize_key(key, flags):
    if not (flags & RGDS_SHADER_OPT_CC9):
        return key
    result = key
    prev = [(0, 0), (0, 0)]
    for cycle in range(2):
        nxt = [None, None]
        for ch in range(2):
            a = src_lane(key, cycle, ch, 0)
            b = src_lane(key, cycle, ch, 1)
            c = src_lane(key, cycle, ch, 2)
            cr = cc9_range(c, ch, True, prev)
            if cc9_product_elided(a, b, cr):
                shift = cycle * 32 + ch * 16
                result &= ~(0xFFF << shift)
            nxt[ch] = cc9_cycle_range(key, cycle, ch, prev)
        prev = [nxt[0], nxt[1]]
    return result

def late_tex_mask(key, flags):
    need = RGDS_SHADER_OPT_CC9 | RGDS_SHADER_OPT_ALPHA_CYCLE0 | RGDS_SHADER_OPT_ALPHA_THRESHOLD
    early = (flags & need) == need and not (flags & RGDS_SHADER_OPT_ALPHA_PATTERN)
    if not early or (flags & RGDS_SHADER_OPT_COPY_ALPHA):
        return 0
    zero = [(0, 0), (0, 0)]
    prev = [cc9_cycle_range(key, 0, 0, zero), cc9_cycle_range(key, 0, 1, zero)]
    first = tex_sources(cc9_lane_sources(key, 0, 1, zero))
    later = tex_sources(cc9_lane_sources(key, 0, 0, zero) |
                        cc9_lane_sources(key, 1, 0, prev) |
                        cc9_lane_sources(key, 1, 1, prev))
    declared = (1 if flags & SHADER_OPT_TEX0 else 0) | (2 if flags & SHADER_OPT_TEX1 else 0)
    return declared & later & ~first

def alpha_key(first, last):
    return (first << (32 * 0 + 16 * 1 + 4 * 3)) | (last << (32 * 1 + 16 * 1 + 4 * 3))

def direct_lane(key, cycle, prev, cc):
    a = src_lane(key, cycle, 1, 0)
    b = src_lane(key, cycle, 1, 1)
    c = src_lane(key, cycle, 1, 2)
    d = src_lane(key, cycle, 1, 3)
    if not (a == b or c == CCS_0 or (cycle == 0 and c in (CCS_COMB, CCS_COMBA))):
        return -1
    if d == CCS_0:
        return 0
    if d == CCS_1:
        return 256
    if d in (CCS_PRIM, CCS_PRIMA):
        return cc["prim"]
    if d in (CCS_ENV, CCS_ENVA):
        return cc["env"]
    if d == CCS_LODF:
        return cc["lod"]
    if d == CCS_PRIMLODF:
        return cc["plod"]
    if d in (CCS_COMB, CCS_COMBA):
        return prev
    return -1

def alpha_below(raw, ref):
    return raw >= 0 and min(raw, 255) < ref

def oracle_reject(key, flags, cc):
    need = RGDS_SHADER_OPT_CC9 | RGDS_SHADER_OPT_ALPHA_THRESHOLD
    if (flags & need) != need or (flags & (RGDS_SHADER_OPT_ALPHA_PATTERN | RGDS_SHADER_OPT_COPY_ALPHA)):
        return 0
    first = direct_lane(key, 0, 0, cc)
    ref = cc["ref"]
    if flags & RGDS_SHADER_OPT_ALPHA_CYCLE0:
        if alpha_below(first, ref):
            return 1
        if not (flags & RGDS_SHADER_OPT_COVERAGE32):
            return 0
        return int(alpha_below(direct_lane(key, 1, first, cc), 32))
    if flags & RGDS_SHADER_OPT_COVERAGE32 and ref < 32:
        ref = 32
    return int(alpha_below(direct_lane(key, 1, first, cc), ref))

def oracle_proof(key, flags, cc, depthtest, preview):
    need = RGDS_SHADER_OPT_CC9 | RGDS_SHADER_OPT_ALPHA_THRESHOLD
    exclude = (SHADER_OPT_TEXTURE_EDGE | RGDS_SHADER_OPT_ALPHA_DITHER |
               RGDS_SHADER_OPT_ALPHA_PATTERN | RGDS_SHADER_OPT_COPY_ALPHA |
               RGDS_SHADER_OPT_DECAL_COMPARE | RGDS_SHADER_OPT_DEPTH_ONLY |
               RGDS_SHADER_OPT_KEEP_COLOR)
    if not depthtest or preview or (flags & need) != need or (flags & exclude):
        return 0  # EXCLUDED
    first = direct_lane(key, 0, 0, cc)
    ref = cc["ref"]
    if flags & RGDS_SHADER_OPT_ALPHA_CYCLE0:
        if first < 0 or alpha_below(first, ref):
            return 1  # UNKNOWN
        if flags & RGDS_SHADER_OPT_COVERAGE32:
            final = direct_lane(key, 1, first, cc)
            if final < 0 or alpha_below(final, 32):
                return 1
    else:
        if flags & RGDS_SHADER_OPT_COVERAGE32 and ref < 32:
            ref = 32
        final = direct_lane(key, 1, first, cc)
        if final < 0 or alpha_below(final, ref):
            return 1
    return 2  # PROVEN

def oracle_tex(value, ia16):
    if ia16:
        return (value >> 8, value >> 8, value >> 8, value & 0xFF)
    r, g, b = value >> 11, (value >> 6) & 31, (value >> 1) & 31
    return ((r << 3) | (r >> 2), (g << 3) | (g >> 2), (b << 3) | (b >> 2), 255 if value & 1 else 0)

def f32(x):
    return struct.unpack("<f", struct.pack("<f", float(x)))[0]

def fbits(x):
    return struct.unpack("<I", struct.pack("<f", f32(x)))[0]

def bits_f(u):
    return struct.unpack("<f", struct.pack("<I", u & 0xFFFFFFFF))[0]

# ---- corpus generation ----
SEEDS = [0x5EED0123, 0xC0FFEE42, 0x0BADC0DE, 0x91DD24FA]

def alpha_profiles():
    return [
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_ALPHA_CYCLE0,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_COVERAGE32,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_ALPHA_CYCLE0 | RGDS_SHADER_OPT_COVERAGE32,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_COVERAGE32 | RGDS_SHADER_OPT_BLEND_RDP5,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_ALPHA_PATTERN,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_COPY_ALPHA,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_ALPHA_DITHER,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD | SHADER_OPT_TEXTURE_EDGE,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_DECAL_COMPARE,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_DEPTH_ONLY,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_KEEP_COLOR,
        PROFILE_BASE,
        RGDS_SHADER_OPT_CC9 | SHADER_OPT_ALPHA,
    ]

def gen_corpus(seeds=SEEDS):
    lines = []
    rng = random.Random(seeds[0] ^ 0xA5A5A5A5)
    # 1. shader source / material key normalization vectors
    edge_keys = [0, 0x3E210F8700010054, 0x8E212E2180000000, 0xFFFFFFFFFFFFFFFF,
                 0x1111111111111111, 0x0123456789ABCDEF, 0xFEDCBA9876543210]
    for k in edge_keys:
        for fl in PROFILES[:6]:
            lines.append(f"SH 0x{k:016x} 0x{fl:08x}")
    for _ in range(90):
        seed = rng.getrandbits(64)
        key = rng.getrandbits(64)
        if rng.randrange(4) == 0:
            key ^= seed
        flags = rng.choice(PROFILES)
        if rng.randrange(7) == 0:
            flags = rng.getrandbits(31)
        lines.append(f"SH 0x{key:016x} 0x{flags:08x}")
    # 2. material flags/layout GBI states
    patterns_hi = [0x00000000, 0x00100000, 0x00200000, 0x00300000,
                   0x00000000 | 0x00000010, 0x00000000 | 0x00000040,
                   0x00000000 | 0x00003000, 0x00000000 | 0x00000080]
    for i in range(160):
        high = rng.getrandbits(32) if i >= 60 else (patterns_hi[i % len(patterns_hi)] | rng.choice([0, 0x40, 0x80, 0x1000, 0x2000, 0x3000]))
        low = rng.getrandbits(32) if i >= 60 else (rng.choice([0, 0x4000, 0x2000, 0x6000, 0x100, 0x300, 0x00000000]) | rng.choice([0x00008000, 0x40000000, 0x00002000, 0x8000]))
        usage = rng.choice([0, SHADER_OPT_TEX0, SHADER_OPT_TEX1, SHADER_OPT_TEX0 | SHADER_OPT_TEX1])
        two = rng.randrange(2); blend = rng.randrange(2); fog = rng.randrange(2)
        edge = rng.randrange(2); thresh = rng.randrange(2); zupd = rng.randrange(2); rgba16 = rng.randrange(2)
        lines.append(f"PLAN 0x{high:08x} 0x{low:08x} 0x{usage:08x} {two} {blend} {fog} {edge} {thresh} {zupd} {rgba16}")
    # 3. alpha proof states
    aprof = alpha_profiles()
    for i in range(420):
        if i % 3 == 0:
            first = rng.choice([CCS_0, CCS_1, CCS_PRIM, CCS_PRIMA, CCS_ENV, CCS_ENVA,
                                CCS_LODF, CCS_PRIMLODF, CCS_COMB, CCS_COMBA, CCS_TEX0, CCS_TEX1A, CCS_SHADEA])
            last = rng.choice([CCS_0, CCS_1, CCS_PRIM, CCS_PRIMA, CCS_ENV, CCS_ENVA,
                               CCS_LODF, CCS_PRIMLODF, CCS_COMB, CCS_COMBA, CCS_TEX0, CCS_TEX1A, CCS_SHADEA])
            key = alpha_key(first, last)
            if rng.randrange(3) == 0:
                key |= rng.getrandbits(16) << 16  # perturb RGB lane
        else:
            key = rng.getrandbits(64)
            if rng.randrange(5) == 0:
                key &= ~0xFFFF0000FFFF  # make alpha lanes direct-ish
                key |= 0
        flags = rng.choice(aprof)
        prim = rng.randrange(256); env = rng.randrange(256)
        lod = rng.randrange(256); plod = rng.randrange(256); ref = rng.randrange(256)
        if rng.randrange(8) == 0:
            ref = rng.choice([0, 1, 31, 32, 33, 127, 128, 254, 255])
        depthtest = 0 if rng.randrange(10) == 0 else 1
        preview = 1 if rng.randrange(10) == 0 else 0
        lines.append(f"ALPHA 0x{key:016x} 0x{flags:08x} {prim} {env} {lod} {plod} {ref} {depthtest} {preview}")
    # 4. texture decode values (palette boundaries + random)
    texvals = [0, 1, 2, 0x7FFF, 0x8000, 0x8001, 0xFFFE, 0xFFFF,
               0x7C00, 0x03E0, 0x001F, 0x0421, 0xF800, 0x07FF]
    for v in texvals:
        lines.append(f"TEX 0x{v:04x} 0")
        lines.append(f"TEX 0x{v:04x} 1")
    for _ in range(120):
        v = rng.randrange(65536)
        lines.append(f"TEX 0x{v:04x} {rng.randrange(2)}")
    # 5. clip / fog / pose boundary states
    edge_f = [0.0, -0.0, 1.0, -1.0, 0.5, -0.5, 1.0001, -1.0001,
              1e-3, -1e-3, 1e-5, 1e-6, 1e-7, 1000.0, -1000.0, 1e30, -1e30,
              float("inf"), float("-inf"), float("nan")]
    edge_bits = [fbits(x) for x in edge_f]
    muloff = [(-32768, 32767), (0, 0), (255, 0), (-128, 127), (32767, -32768), (1, 0)]
    for i in range(220):
        if i < len(edge_bits) * 2:
            xb = rng.choice(edge_bits); yb = rng.choice(edge_bits)
            zb = rng.choice(edge_bits); wb = rng.choice(edge_bits)
        else:
            xb = fbits(rng.choice([-4, 4]) * rng.randrange(-8, 9) / 4.0)
            yb = fbits(rng.choice([-4, 4]) * rng.randrange(-8, 9) / 4.0)
            zb = fbits(rng.choice([-4, 4]) * rng.randrange(-8, 9) / 4.0)
            wb = fbits(rng.choice([-4, 4]) * rng.randrange(0, 9) / 4.0)
        mul, off = rng.choice(muloff)
        lines.append(f"CLIP 0x{xb:08x} 0x{yb:08x} 0x{zb:08x} 0x{wb:08x} {mul} {off}")
    # 6. replay record sequences with mock GL
    prog_defs = [
        alpha_key(CCS_0, CCS_0),    # always reject (final 0)
        alpha_key(CCS_1, CCS_1),    # always pass (final 255)
        alpha_key(CCS_PRIMA, CCS_ENVA),
        alpha_key(CCS_0, CCS_PRIMA),
        rng.getrandbits(64),
    ]
    prog_flags = [
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD,
        PROFILE_BASE | RGDS_SHADER_OPT_ALPHA_THRESHOLD,
        rng.choice(aprof),
    ]
    for idx in range(8):
        key = prog_defs[idx % len(prog_defs)] if idx < len(prog_defs) else rng.getrandbits(64)
        fl = prog_flags[idx % len(prog_flags)] if idx < len(prog_flags) else rng.choice(PROFILES)
        ref = 128 if idx == 0 else 0
        lines.append(f"PROG {idx} 0x{key:016x} 0x{fl:08x} {ref}")
    record_count = 0
    for rec_idx in range(6):
        lines.append(f"RBEGIN {rec_idx & 1}")
        nbat = 12 + (rec_idx % 4) * 3
        for b in range(nbat):
            prog = (b % 8)
            seed = rng.getrandbits(32)
            nverts = rng.choice([3, 3, 6, 9])
            raw = rng.randrange(2)
            target = 1 if (rng.randrange(12) == 0) else 0
            pp = rng.randrange(2)
            # ensure some deterministic constant-alpha reject/pass batches
            if b == 0:
                prog = 0; target = 0; pp = 0
            if b == 1:
                prog = 1; target = 0; pp = 0
            alpha_ref = rng.choice([0, 1, 32, 64, 128, 200, 255]) if b != 0 else 1
            if b == 1:
                alpha_ref = 128
            prim = rng.randrange(256); env = rng.randrange(256)
            lod = rng.randrange(256); plod = rng.randrange(256)
            fog = [rng.randrange(256) for _ in range(4)]
            if rng.randrange(9) == 0:
                fog[3] = rng.choice([0, 7, 8, 247, 248, 255])
            vp = [rng.choice([-8, -1, 0, 1, 160, 319, 320, 321]),
                  rng.choice([-8, -1, 0, 1, 120, 239, 240, 241]),
                  rng.choice([0, 1, 100, 320, 400]), rng.choice([0, 1, 80, 240, 300])]
            # explicit empty/outside scissor cases on selected batches
            if b % 5 == 2 and target == 0:
                sc = [rng.choice([0, 10, 320]), rng.choice([0, 20, 240]), 0, rng.choice([0, 100])]
            elif b % 5 == 3 and target == 0:
                sc = [rng.choice([-500, -20, 320, 40000]), rng.choice([-10, 0, 240, 40000]),
                      rng.choice([10, 100, 500]), rng.choice([10, 100])]
            else:
                sc = [rng.choice([-20, 0, 1, 10]), rng.choice([-20, 0, 1, 10]),
                      rng.choice([0, 1, 320, 500]), rng.choice([0, 1, 240, 500])]
            sc_on = rng.randrange(2) if b % 5 not in (2, 3) else 1
            depthtest = rng.randrange(2); depthmask = rng.randrange(2)
            blend = rng.randrange(2); decal = rng.randrange(2)
            tex = []
            for u in range(2):
                if rng.randrange(6) == 0:
                    tid = 0
                else:
                    tid = rng.choice([51, 52, 99])
                mode = rng.randrange(128)  # filter 2b, cms 2b, cmt 2b, constant 1b
                slot = rng.randrange(8)
                tex.extend([tid, mode, slot])
            toks = [seed, nverts, prog, raw, target, pp, alpha_ref, prim, env, lod, plod,
                    *fog, *vp, *sc, sc_on, depthtest, depthmask, blend, decal, *tex]
            lines.append("RB " + " ".join(str(x) for x in toks))
        lines.append("REND")
        record_count += 1
    return "\n".join(lines) + "\n"

# ---- runner / verification ----
def compile_harness(build_dir: Path) -> Path:
    cc = os.environ.get("CC", "cc")
    build_dir.mkdir(parents=True, exist_ok=True)
    exe = build_dir / "phase3_fuzz_fixture"
    srcs = [ROOT / "port/rgds_shader_source.c", ROOT / "port/rgds_replay_record.c",
            ROOT / "tests/phase3_fuzz_fixture.c"]
    cmd = [cc, "-std=c11", "-O2", "-g", "-Wall", "-Wextra", "-Werror",
           "-D_LANGUAGE_C", "-I" + str(ROOT / "contracts"), "-I" + str(ROOT / "port"),
           "-I" + str(ROOT / "donor/port/src/gfx"), "-I" + str(ROOT / "donor/include")]
    if os.environ.get("RGDS_P3_FUZZ_SANITIZE", "1") != "0":
        cmd += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
    cmd += [str(s) for s in srcs] + ["-lm", "-o", str(exe)]
    subprocess.run(cmd, cwd=ROOT, check=True)
    return exe

def run_harness(exe: Path, corpus: Path):
    env = dict(os.environ)
    env.setdefault("ASAN_OPTIONS", "detect_leaks=1:abort_on_error=1")
    env.setdefault("UBSAN_OPTIONS", "halt_on_error=1:print_stacktrace=1")
    proc = subprocess.run([str(exe), str(corpus)], cwd=ROOT, env=env,
                          text=True, capture_output=True, timeout=120)
    if proc.returncode != 0:
        raise AssertionError(f"harness rc={proc.returncode}\nstdout={proc.stdout}\nstderr={proc.stderr}")
    if "runtime error:" in proc.stderr or "ERROR: AddressSanitizer" in proc.stderr:
        raise AssertionError(f"sanitizer diagnostic:\n{proc.stderr}")
    return proc.stdout

def verify_output(corpus_text: str, out_text: str):
    lines = [l for l in corpus_text.splitlines() if l.strip() and not l.startswith("#")]
    outs = [l.split() for l in out_text.splitlines() if l.strip()]
    # Build expected record stats from input lines.
    rec_info = []
    current = None
    for line in lines:
        t = line.split()
        if t[0] == "RBEGIN":
            current = {"rb": 0, "nv": 0, "empty_sc": 0, "const_alpha": 0, "target0_sc0": 0}
        elif t[0] == "RB":
            assert current is not None
            current["rb"] += 1
            nverts = int(t[2]); current["nv"] += nverts
        elif t[0] == "REND":
            assert current is not None
            rec_info.append(current); current = None
    assert current is None and len(rec_info) == sum(1 for l in lines if l.startswith("REND"))
    oi = 0
    counts = {"SH": 0, "PLAN": 0, "AL": 0, "TEX": 0, "CL": 0, "RC": 0}
    for line in lines:
        t = line.split()
        if t[0] in ("PROG", "RBEGIN", "RB", "REND"):
            if t[0] == "REND":
                o = outs[oi]; oi += 1
                counts["RC"] += 1
                assert o[0] == "RC", o
                ridx = int(o[1]); nv = int(o[2]); nb = int(o[3]); merged = int(o[4])
                inp = int(o[5]); examined = int(o[6]); candidates = int(o[7])
                empty_skip = int(o[8]); const_skip = int(o[9]); preview = int(o[10])
                ri = rec_info[ridx]
                assert nv == ri["nv"], (ridx, nv, ri["nv"])
                assert inp == ri["rb"], (ridx, inp, ri["rb"])
                assert nb + merged == ri["rb"], (ridx, nb, merged, ri["rb"])
                assert nb <= ri["rb"] and merged <= ri["rb"]
                assert empty_skip <= nb and const_skip <= nb
                assert empty_skip + const_skip <= nb
                assert preview <= nb
                assert examined <= inp
                assert candidates <= examined
            continue
        cmd = t[0]
        if cmd not in ("SH", "PLAN", "ALPHA", "TEX", "CLIP"):
            continue
        o = outs[oi]; oi += 1
        if cmd == "SH":
            counts["SH"] += 1
            assert o[0] == "SH"
            key = int(t[1], 0); flags = int(t[2], 0)
            norm_out = int(o[3], 16); late_out = int(o[4])
            norm = normalize_key(key, flags)
            assert norm_out == norm, (t, o, norm)
            assert late_out == late_tex_mask(key, flags), (t, o, late_tex_mask(key, flags))
        elif cmd == "PLAN":
            counts["PLAN"] += 1
            assert o[0] == "PLAN"
            flags = int(o[1], 16); f2 = int(o[2], 16)
            blend = int(o[3]); fog = int(o[4]); use_alpha = int(o[5]); test_first = int(o[6]); cycle = int(o[7])
            assert ((flags & SHADER_OPT_FOG) != 0) == bool(fog)
            assert (flags & SHADER_OPT_ALPHA != 0) == bool(use_alpha)
            color_cycle = cycle in (0, 1 << 20)
            assert ((flags & RGDS_SHADER_OPT_CC9) != 0) == color_cycle
            assert blend in (0, 1) and fog in (0, 1) and use_alpha in (0, 1)
            assert test_first in (0, 1)
            if test_first:
                assert flags & RGDS_SHADER_OPT_ALPHA_CYCLE0
        elif cmd == "ALPHA":
            counts["AL"] += 1
            assert o[0] == "AL"
            key = int(t[1], 0); flags = int(t[2], 0)
            cc = {"prim": int(t[3]), "env": int(t[4]), "lod": int(t[5]),
                  "plod": int(t[6]), "ref": int(t[7])}
            depthtest = int(t[8]); preview = int(t[9])
            reject = int(o[1]); proof = int(o[2]); lab = int(o[3]); variant = int(o[4], 16)
            exp_rej = oracle_reject(key, flags, cc)
            exp_proof = oracle_proof(key, flags, cc, depthtest, preview)
            remove = RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_ALPHA_CYCLE0 | RGDS_SHADER_OPT_COVERAGE32
            exp_lab = 1 if (exp_proof == 2 and not (flags & (RGDS_SHADER_OPT_PROBE_FLAT_RGB |
                                                              RGDS_SHADER_OPT_PROBE_DEC_UNCHECKED))) else 0
            exp_var = (flags & ~remove) if exp_lab else 0xFFFFFFFF
            assert (reject, proof, lab, variant) == (exp_rej, exp_proof, exp_lab, exp_var), (
                t, o, (exp_rej, exp_proof, exp_lab, exp_var))
        elif cmd == "TEX":
            counts["TEX"] += 1
            assert o[0] == "TEX"
            value = int(t[1], 0); ia16 = int(t[2])
            rgba = tuple(int(o[3][i:i + 2], 16) for i in (0, 2, 4, 6))
            assert rgba == oracle_tex(value, ia16), (t, o, oracle_tex(value, ia16))
        elif cmd == "CLIP":
            counts["CL"] += 1
            assert o[0] == "CL"
            x, y, z, w = (bits_f(int(t[i], 0)) for i in range(1, 5))
            mul = int(t[5], 0); off = int(t[6], 0)
            oc = int(o[1], 16); fog_bits = int(o[2], 16); depth_ok = int(o[3])
            def outcode(x, y, z, w):
                return (int(x < -w) | (int(x > w) << 1) | (int(y < -w) << 2) |
                        (int(y > w) << 3) | (int(z > w) << 5))
            assert oc == outcode(x, y, z, w), (t, o, outcode(x, y, z, w))
            if w <= f32(1e-6):
                exp_fog = f32(255.0)
            elif math.isnan(z) or math.isnan(w) or not math.isfinite(z) or not math.isfinite(w):
                exp_fog = None
            else:
                exp_fog = f32(f32(f32(z / w) * f32(mul)) + f32(off))
                exp_fog = 0.0 if exp_fog < 0.0 else (255.0 if exp_fog > 255.0 else exp_fog)
                exp_fog = f32(exp_fog)
            if exp_fog is not None:
                got = bits_f(fog_bits)
                if math.isnan(exp_fog):
                    assert math.isnan(got), (t, o, exp_fog)
                else:
                    assert fbits(got) == fbits(exp_fog), (t, o, exp_fog)
            exp_depth = (math.isfinite(x) and math.isfinite(y) and math.isfinite(z) and
                         math.isfinite(w) and w > f32(1e-3) and z >= -w and z <= w)
            assert bool(depth_ok) == exp_depth, (t, o, exp_depth)
    assert oi == len(outs), (oi, len(outs))
    return counts

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--corpus-out", help="write generated corpus to this path")
    ap.add_argument("--corpus-file", help="run an existing corpus instead of generating")
    ap.add_argument("--write-corpus", help="write canonical fixed-seed corpus and exit")
    ap.add_argument("--no-sanitize", action="store_true")
    args = ap.parse_args()
    if args.no_sanitize:
        os.environ["RGDS_P3_FUZZ_SANITIZE"] = "0"
    if args.write_corpus:
        text = gen_corpus(SEEDS)
        path = Path(args.write_corpus)
        path.write_text(text, encoding="utf-8")
        print(f"WROTE {path} lines={len(text.splitlines())} sha256={__import__('hashlib').sha256(text.encode()).hexdigest()}")
        return 0
    if args.corpus_file:
        corpus_path = Path(args.corpus_file)
        text = corpus_path.read_text(encoding="utf-8")
    else:
        text = gen_corpus(SEEDS)
        if args.corpus_out:
            corpus_path = Path(args.corpus_out)
            corpus_path.write_text(text, encoding="utf-8")
        else:
            corpus_path = ROOT / "build" / "phase3_fuzz_corpus.txt"
            corpus_path.parent.mkdir(parents=True, exist_ok=True)
            corpus_path.write_text(text, encoding="utf-8")
    exe = compile_harness(ROOT / "build")
    out1 = run_harness(exe, corpus_path)
    out2 = run_harness(exe, corpus_path)
    assert out1 == out2, "harness output is not deterministic across two identical runs"
    counts = verify_output(text, out1)
    import hashlib
    digest = hashlib.sha256(out1.encode()).hexdigest()
    print(f"PASS: fuzz_gbi deterministic corpus lines={len(text.splitlines())} "
          f"sh={counts['SH']} plan={counts['PLAN']} alpha={counts['AL']} "
          f"tex={counts['TEX']} clip={counts['CL']} replay_records={counts['RC']} "
          f"output_sha256={digest}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
