#define _POSIX_C_SOURCE 200809L
/* Deterministic host golden-vector generator for Phase III test infra.
 * Uses only real port modules and mock GL callbacks; no ROM, no GPU, no
 * real game execution. Writes raw state/output buffers per vector to the
 * output directory; tools/phase3/golden_hashes.py hashes those files and
 * compares against the checked-in expected hashes. */
#include "rgds_shader_source.h"
#include "rgds_material.h"
#include "rgds_material_key_lab.h"
#include "rgds_alpha_pass_lab.h"
#include "rgds_texture_key.h"
#include "rgds_clip.h"
#include "rgds_pose.h"
#include "rgds_replay_record.h"
#include "rgds_replay_state.h"
#include "rgds_compositor.h"
#include "rgds_render_targets.h"
#include "rgds_texture_resources.h"
#include "rgds_settings.h"
#include "rgds_settings_internal.h"
#include "p3_profile.h"
#include "frame_clock.h"
#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct Buf { uint8_t *p; size_t n, cap; };
static void bgrow(struct Buf *b, size_t extra) {
    if (b->n + extra <= b->cap) return;
    size_t cap = b->cap ? b->cap : 4096;
    while (cap < b->n + extra) cap *= 2;
    uint8_t *p = realloc(b->p, cap);
    assert(p);
    b->p = p; b->cap = cap;
}
static void bput(struct Buf *b, const void *p, size_t n) {
    if (!n) return;
    bgrow(b, n); memcpy(b->p + b->n, p, n); b->n += n;
}
static void bput_u8(struct Buf *b, uint8_t v) { bput(b, &v, 1); }
static void bput_u32(struct Buf *b, uint32_t v) {
    uint8_t x[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    bput(b, x, 4);
}
static void bput_u64(struct Buf *b, uint64_t v) {
    uint8_t x[8];
    for (unsigned i = 0; i < 8; i++) x[i] = (uint8_t)(v >> (8u * i));
    bput(b, x, 8);
}
static void bput_i32(struct Buf *b, int32_t v) { bput_u32(b, (uint32_t)v); }
static void bput_f32(struct Buf *b, float v) { uint32_t u; memcpy(&u, &v, 4); bput_u32(b, u); }
static void bput_cstr(struct Buf *b, const char *s) {
    uint32_t n = s ? (uint32_t)strlen(s) : 0u;
    bput_u32(b, n);
    if (n) bput(b, s, n);
}
static void vec_write(const char *dir, const char *name, const struct Buf *b) {
    char path[1024];
    int n = snprintf(path, sizeof path, "%s/%s.bin", dir, name);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "wb");
    assert(f);
    if (b->n) assert(fwrite(b->p, 1, b->n, f) == b->n);
    assert(fclose(f) == 0);
    printf("VECTOR %s %zu\n", name, b->n);
}

/* ---------- shader sources + material keys ---------- */
static uint64_t xorshift(uint64_t *s) {
    *s ^= *s << 13; *s ^= *s >> 7; *s ^= *s << 17; return *s;
}
static const uint32_t material_profiles[] = {
    RGDS_SHADER_OPT_CC9 | SHADER_OPT_ALPHA | SHADER_OPT_TEX0 | SHADER_OPT_TEX1,
    RGDS_SHADER_OPT_CC9 | SHADER_OPT_ALPHA | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_ALPHA_CYCLE0,
    RGDS_SHADER_OPT_CC9 | SHADER_OPT_ALPHA | RGDS_SHADER_OPT_ALPHA_THRESHOLD |
        RGDS_SHADER_OPT_COVERAGE32 | RGDS_SHADER_OPT_BLEND_RDP5,
    RGDS_SHADER_OPT_CC9 | RGDS_SHADER_OPT_RGB555 | SHADER_OPT_FOG | RGDS_SHADER_OPT_FOG_RDP5,
    RGDS_SHADER_OPT_CC9 | RGDS_SHADER_OPT_DECAL_COMPARE | RGDS_SHADER_OPT_MID_TEXEL | RGDS_SHADER_OPT_AFFINE_UV,
    RGDS_SHADER_OPT_CC9 | RGDS_SHADER_OPT_ALPHA_PATTERN | RGDS_SHADER_OPT_ALPHA_THRESHOLD |
        RGDS_SHADER_OPT_SHADE_PATTERN,
    RGDS_SHADER_OPT_CC9 | RGDS_SHADER_OPT_DEPTH_ONLY | RGDS_SHADER_OPT_ALPHA_THRESHOLD,
    RGDS_SHADER_OPT_CC9 | RGDS_SHADER_OPT_COPY_ALPHA | RGDS_SHADER_OPT_ALPHA_CYCLE0 | RGDS_SHADER_OPT_ALPHA_THRESHOLD,
    RGDS_SHADER_OPT_CC9 | RGDS_SHADER_OPT_PROBE_FLAT_RGB,
    RGDS_SHADER_OPT_CC9 | RGDS_SHADER_OPT_KEEP_COLOR,
    RGDS_SHADER_OPT_CC8_REFERENCE | SHADER_OPT_TEX0,
    0,
};
static const uint64_t material_keys[] = {
    0, UINT64_C(0x3e210f8700010054), UINT64_C(0x8e212e2180000000),
    UINT64_C(0x1111111111111111), UINT64_C(0xffffffffffffffff),
    UINT64_C(0x0123456789abcdef), UINT64_C(0xfedcba9876543210),
    UINT64_C(0x8001800180018001), UINT64_C(0x7ff07ff07ff07ff0),
};

static void gen_shader(struct Buf *b) {
    for (size_t i = 0; i < sizeof material_keys / sizeof material_keys[0]; i++) {
        for (size_t p = 0; p < sizeof material_profiles / sizeof material_profiles[0]; p++) {
            uint32_t flags = material_profiles[p];
            for (unsigned exact = 0; exact < 4; exact++) {
                char src[16384];
                assert(rgds_shader_fragment_source_ex(src, sizeof src, material_keys[i], flags, exact));
                bput_u64(b, material_keys[i]); bput_u32(b, flags); bput_u32(b, exact);
                bput_cstr(b, src);
                bput_u32(b, rgds_shader_late_tex_mask(material_keys[i], flags));
            }
        }
    }
    /* Deterministic generated keys/flags (fixed seed). */
    uint64_t seed = UINT64_C(0xc09d1206723a541e);
    for (unsigned i = 0; i < 48; i++) {
        uint64_t key = xorshift(&seed);
        uint32_t flags = material_profiles[i % (sizeof material_profiles / sizeof material_profiles[0])];
        char src[16384];
        assert(rgds_shader_fragment_source(src, sizeof src, key, flags));
        bput_u64(b, key); bput_u32(b, flags);
        bput_cstr(b, src);
        bput_u32(b, rgds_shader_late_tex_mask(key, flags));
    }
}

static void gen_material_key(struct Buf *b) {
    uint64_t keys[256];
    size_t nk = 0;
    for (size_t i = 0; i < sizeof material_keys / sizeof material_keys[0]; i++) keys[nk++] = material_keys[i];
    uint64_t seed = UINT64_C(0x91dd24fa8ac1347b);
    while (nk < 256) keys[nk++] = xorshift(&seed);
    for (size_t i = 0; i < nk; i++) {
        for (size_t p = 0; p < sizeof material_profiles / sizeof material_profiles[0]; p++) {
            uint32_t flags = material_profiles[p];
            uint64_t norm = rgds_material_source_key(keys[i], flags);
            assert(rgds_material_source_key(norm, flags) == norm);
            assert(!((keys[i] ^ norm) & UINT64_C(0xf000f000f000f000)));
            char src1[16384], src2[16384];
            assert(rgds_shader_fragment_source(src1, sizeof src1, keys[i], flags));
            assert(rgds_shader_fragment_source(src2, sizeof src2, norm, flags));
            assert(strcmp(src1, src2) == 0);
            assert(rgds_shader_late_tex_mask(keys[i], flags) == rgds_shader_late_tex_mask(norm, flags));
            bput_u64(b, keys[i]); bput_u32(b, flags); bput_u64(b, norm);
            bput_u32(b, rgds_shader_late_tex_mask(keys[i], flags));
        }
    }
}

/* ---------- material plan from raw other-mode words ---------- */
/* Donor GBL_c1/c2 use signed-int shifts (UB for 2/3 << 30 under UBSan);
 * cast operands explicitly in this host fixture, matching production's
 * uint32_t casts. */
#define GBL1(a,b,c,d) (((uint32_t)(a)<<30)|((uint32_t)(b)<<26)|((uint32_t)(c)<<22)|((uint32_t)(d)<<18))
#define GBL2(a,b,c,d) (((uint32_t)(a)<<28)|((uint32_t)(b)<<24)|((uint32_t)(c)<<20)|((uint32_t)(d)<<16))
struct PlanCase {
    uint32_t high, low, usage;
    int two, blend, fog, edge, thresh, zupd, rgba16;
};
static void gen_material_plan(struct Buf *b) {
    const uint32_t hi_cycle[4] = { G_CYC_1CYCLE, G_CYC_2CYCLE, G_CYC_COPY, G_CYC_FILL };
    const uint32_t ad[] = { G_AD_PATTERN, G_AD_NOTPATTERN, G_AD_NOISE, G_AD_DISABLE };
    const uint32_t cd[] = { G_CD_MAGICSQ, G_CD_BAYER, G_CD_NOISE, G_CD_DISABLE };
    const uint32_t tf[] = { G_TF_POINT, G_TF_AVERAGE, G_TF_BILERP };
    const uint32_t tc[] = { G_TC_CONV, G_TC_FILTCONV, G_TC_FILT };
    const uint32_t fb[] = {
        GBL1(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA),
        GBL1(G_BL_CLR_BL, G_BL_0, G_BL_CLR_MEM, G_BL_1MA),
        GBL1(G_BL_CLR_IN, G_BL_A_FOG, G_BL_CLR_IN, G_BL_1MA),
        GBL1(G_BL_CLR_FOG, G_BL_A_FOG, G_BL_CLR_IN, G_BL_1MA),
        GBL1(G_BL_CLR_IN, G_BL_A_SHADE, G_BL_CLR_IN, G_BL_1MA),
        GBL1(G_BL_CLR_MEM, G_BL_A_MEM, G_BL_CLR_IN, G_BL_1MA) |
        GBL2(G_BL_CLR_IN, G_BL_0, G_BL_CLR_MEM, G_BL_1MA),
    };
    const uint32_t nfb = (uint32_t)(sizeof fb / sizeof fb[0]);
    uint64_t seed = UINT64_C(0x5eed0123456789ab);
    unsigned cases = 0;
    for (unsigned i = 0; i < 512; i++) {
        struct PlanCase c;
        memset(&c, 0, sizeof c);
        c.high = hi_cycle[i % 4] | ad[(i >> 2) & 3] | cd[(i >> 4) & 3] |
                 tf[(i >> 6) % 3] | tc[(i >> 8) % 3] |
                 ((i & 1) ? G_TP_NONE : G_TP_PERSP) | ((i & 2) ? (3u << G_MDSFT_TEXTLUT) : 0u);
        c.low = fb[(i >> 1) % nfb] |
                ((i & 1) ? FORCE_BL : 0) | ((i & 2) ? ALPHA_CVG_SEL : 0) |
                ((i & 4) ? G_ZS_PRIM : 0) |
                ((uint32_t)(i / 16) & 0xffffu);
        c.usage = ((i & 4) ? SHADER_OPT_TEX0 : 0) | ((i & 8) ? SHADER_OPT_TEX1 : 0);
        c.two = (i % 17) == 0;
        c.blend = (i & 1) != 0;
        c.fog = (i & 2) != 0;
        c.edge = (i & 4) != 0;
        c.thresh = (i & 8) != 0;
        c.zupd = (i & 16) != 0;
        c.rgba16 = (i & 32) != 0;
        struct RgdsBlendCache cache = {0};
        struct RgdsMaterial m1 = rgds_material_plan(&cache, c.high, c.low, c.two, c.blend, c.fog,
            c.edge, c.thresh, c.zupd, c.rgba16);
        struct RgdsMaterial m2 = rgds_material_plan(&cache, c.high, c.low, c.two, c.blend, c.fog,
            c.edge, c.thresh, c.zupd, c.rgba16);
        assert(m1.flags == m2.flags && m1.blend == m2.blend && m1.fog == m2.fog &&
               m1.use_alpha == m2.use_alpha && m1.test_first_alpha == m2.test_first_alpha);
        uint32_t f = rgds_material_flags(m1, c.usage, c.high, c.low, c.rgba16);
        bput_u32(b, c.high); bput_u32(b, c.low); bput_u32(b, c.usage);
        bput_u8(b, (uint8_t)c.two); bput_u8(b, (uint8_t)c.blend); bput_u8(b, (uint8_t)c.fog);
        bput_u8(b, (uint8_t)c.edge); bput_u8(b, (uint8_t)c.thresh); bput_u8(b, (uint8_t)c.zupd);
        bput_u8(b, (uint8_t)c.rgba16);
        bput_u32(b, m1.flags); bput_u8(b, (uint8_t)m1.blend); bput_u8(b, (uint8_t)m1.fog);
        bput_u8(b, (uint8_t)m1.use_alpha); bput_u8(b, (uint8_t)m1.test_first_alpha);
        bput_u32(b, f);
        cases++;
    }
    for (unsigned i = 0; i < 128; i++) {
        uint64_t word = xorshift(&seed);
        struct PlanCase c = { (uint32_t)word, (uint32_t)(word >> 32), (uint32_t)word,
            (int)((word >> 7) & 1), (int)((word >> 8) & 1), (int)((word >> 9) & 1),
            (int)((word >> 10) & 1), (int)((word >> 11) & 1), (int)((word >> 12) & 1),
            (int)((word >> 13) & 1) };
        struct RgdsBlendCache cache = {0};
        struct RgdsMaterial m = rgds_material_plan(&cache, c.high, c.low, c.two, c.blend, c.fog,
            c.edge, c.thresh, c.zupd, c.rgba16);
        uint32_t f = rgds_material_flags(m, c.usage, c.high, c.low, c.rgba16);
        bput_u32(b, c.high); bput_u32(b, c.low); bput_u32(b, c.usage);
        bput_u32(b, m.flags); bput_u8(b, (uint8_t)m.blend); bput_u8(b, (uint8_t)m.fog);
        bput_u8(b, (uint8_t)m.use_alpha); bput_u8(b, (uint8_t)m.test_first_alpha);
        bput_u32(b, f);
        cases++;
    }
    bput_u32(b, cases);
}

/* ---------- alpha proof matrix ---------- */
static uint64_t asrc(unsigned c, unsigned ch, unsigned s, unsigned v) {
    return (uint64_t)v << (32u * c + 16u * ch + 4u * s);
}
static uint64_t alpha_key(unsigned first, unsigned last) {
    return asrc(0, 1, 3, first) | asrc(1, 1, 3, last);
}
static void gen_alpha_proof(struct Buf *b) {
    const uint32_t base = RGDS_SHADER_OPT_CC9 | SHADER_OPT_ALPHA | RGDS_SHADER_OPT_ALPHA_THRESHOLD;
    const uint32_t remove = RGDS_SHADER_OPT_ALPHA_THRESHOLD |
        RGDS_SHADER_OPT_ALPHA_CYCLE0 | RGDS_SHADER_OPT_COVERAGE32;
    struct GfxCombineConsts cc = {0};
    const uint64_t key = alpha_key(CCS_PRIMA, CCS_ENVA);
    unsigned entries = 0;
    for (unsigned a = 0; a < 256; a++) {
        for (unsigned ref = 0; ref < 256; ref++) {
            unsigned final = (a * 37u + ref * 73u) & 255u;
            cc.prim[3] = (uint8_t)a; cc.env[3] = (uint8_t)final; cc.alpha_ref = (uint8_t)ref;
            for (unsigned mode = 0; mode < 4; mode++) {
                uint32_t f = base | ((mode & 1) ? RGDS_SHADER_OPT_ALPHA_CYCLE0 : 0) |
                    ((mode & 2) ? RGDS_SHADER_OPT_COVERAGE32 : 0);
                uint32_t variant = UINT32_MAX;
                int reject = rgds_alpha_proven_reject(key, f, &cc);
                enum RgdsAlphaPassProof proof = rgds_alpha_pass_proof(key, f, &cc, 1, 0);
                int lab = rgds_alpha_pass_lab_flags(key, f, &cc, 1, 0, &variant);
                bput_u8(b, (uint8_t)a); bput_u8(b, (uint8_t)ref); bput_u8(b, (uint8_t)mode);
                bput_u8(b, (uint8_t)reject); bput_u8(b, (uint8_t)proof);
                bput_u8(b, (uint8_t)lab); bput_u32(b, variant == UINT32_MAX ? 0xffffffffu : variant);
                entries++;
            }
        }
    }
    /* Direct D sources across aliases and edge refs. */
    const unsigned inputs[] = {CCS_0, CCS_1, CCS_PRIM, CCS_PRIMA, CCS_ENV, CCS_ENVA,
        CCS_LODF, CCS_PRIMLODF, CCS_COMB, CCS_COMBA, CCS_TEX0, CCS_TEX1A, CCS_SHADEA};
    const int bytes[] = {0, 255, 23, 23, 181, 181, 57, 92, 0, 0, -1, -1, -1};
    cc.prim[3] = 23; cc.env[3] = 181; cc.lod_frac = 57; cc.prim_lod_frac = 92;
    for (unsigned i = 0; i < sizeof inputs / sizeof inputs[0]; i++) {
        for (unsigned r = 0; r < 256; r++) {
            cc.alpha_ref = (uint8_t)r;
            uint64_t k = alpha_key(inputs[i], CCS_COMBA);
            uint32_t variant = UINT32_MAX;
            bput_u8(b, (uint8_t)i); bput_u8(b, (uint8_t)r); bput_u8(b, (uint8_t)bytes[i]);
            bput_u8(b, (uint8_t)rgds_alpha_proven_reject(k, base, &cc));
            bput_u8(b, (uint8_t)rgds_alpha_pass_proof(k, base, &cc, 1, 0));
            bput_u8(b, (uint8_t)rgds_alpha_pass_lab_flags(k, base, &cc, 1, 0, &variant));
            bput_u32(b, variant == UINT32_MAX ? 0xffffffffu : variant);
            entries++;
        }
    }
    /* Excluded and invalid inputs. */
    const uint32_t excluded[] = {SHADER_OPT_TEXTURE_EDGE, RGDS_SHADER_OPT_ALPHA_DITHER,
        RGDS_SHADER_OPT_ALPHA_PATTERN, RGDS_SHADER_OPT_COPY_ALPHA,
        RGDS_SHADER_OPT_DECAL_COMPARE, RGDS_SHADER_OPT_DEPTH_ONLY, RGDS_SHADER_OPT_KEEP_COLOR};
    cc.prim[3] = 128; cc.env[3] = 31; cc.alpha_ref = 128;
    uint32_t f = base | RGDS_SHADER_OPT_ALPHA_CYCLE0;
    for (unsigned i = 0; i < sizeof excluded / sizeof excluded[0]; i++) {
        uint32_t variant = UINT32_MAX;
        uint64_t k = alpha_key(CCS_PRIMA, CCS_TEX0A);
        bput_u32(b, excluded[i]);
        bput_u8(b, (uint8_t)rgds_alpha_proven_reject(k, f | excluded[i], &cc));
        bput_u8(b, (uint8_t)rgds_alpha_pass_proof(k, f | excluded[i], &cc, 1, 0));
        bput_u8(b, (uint8_t)rgds_alpha_pass_lab_flags(k, f | excluded[i], &cc, 1, 0, &variant));
        bput_u32(b, variant == UINT32_MAX ? 0xffffffffu : variant);
        entries++;
    }
    bput_u32(b, entries);
    (void)remove;
}

/* ---------- texture key + decode + clip/pose extremes ---------- */
static void gen_texture_key(struct Buf *b) {
    for (unsigned mode = 0; mode < 2; mode++) {
        for (unsigned v = 0; v < 65536; v++) {
            uint8_t rgba[4];
            rgds_texture_decode_ci(rgba, mode != 0, (uint16_t)v);
            bput(b, rgba, 4);
        }
    }
    struct Buf *out = b;
    uint64_t seed = UINT64_C(0x7e57a11f00d12345);
    for (unsigned i = 0; i < 2048; i++) {
        uint64_t w = xorshift(&seed);
        uint32_t size = (uint32_t)w & 0x7fffffff;
        uint32_t row = (uint32_t)(w >> 32) & 0xffff;
        uint32_t stride = (uint32_t)(w >> 48) & 0xffff;
        if (i < 64) { size = (uint32_t)i * 127u; row = i & 15u; stride = (i * 3u) & 31u; }
        uintptr_t start = (uintptr_t)(w & 0x7fffffff), end = start + ((uintptr_t)(w >> 31) & 0xffff);
        uint8_t cms = (uint8_t)(w & 3u), cmt = (uint8_t)((w >> 2) & 3u);
        uint32_t uls = (uint32_t)(w >> 4) & 0xfffu, ult = (uint32_t)(w >> 16) & 0xfffu;
        uint32_t lrs = (uint32_t)(w >> 28) & 0xfffu, lrt = (uint32_t)(w >> 40) & 0xfffu;
        uint8_t masks = (uint8_t)(w & 15u), maskt = (uint8_t)((w >> 8) & 15u);
        uint32_t fmt = (i & 1) ? 2u : 1u, siz = (i & 2) ? 2u : 1u;
        uint64_t extent = rgds_texture_extent(size, row, stride);
        int hit = rgds_texture_range_hit((uintptr_t)(w >> 16 & 0xffff), size, row, stride, start, end) ? 1 : 0;
        uint32_t mir = rgds_texture_mirror_key(cms, cmt, uls, ult, lrs, lrt);
        uint8_t wrap = rgds_texture_wrap_masks(cms, cmt, masks, maskt);
        uint32_t pitch = rgds_texture_load_pitch(w & 1, (uint32_t)(w >> 8), (uint32_t)(w >> 16));
        int ia16 = rgds_texture_tlut_ia16(fmt, w >> 20) ? 1 : 0;
        unsigned pcount = rgds_texture_palette_count(fmt, siz);
        uint32_t poff = rgds_texture_palette_offset(fmt, siz, (uint8_t)(w >> 4));
        int one = rgds_texture_rect_one_to_one(w & 1, (uint32_t)(w >> 1) & 63u, (uint32_t)(w >> 7) & 63u,
            (uint8_t)(w >> 13), (uint8_t)(w >> 21)) ? 1 : 0;
        int lod = rgds_texture_lod_force_max((uint32_t)w, w & 1, (uint8_t)(w >> 1)) ? 1 : 0;
        bput_u64(out, extent); bput_u8(out, (uint8_t)hit); bput_u32(out, mir); bput_u8(out, wrap);
        bput_u32(out, pitch); bput_u8(out, (uint8_t)ia16); bput_u32(out, pcount); bput_u32(out, poff);
        bput_u8(out, (uint8_t)one); bput_u8(out, (uint8_t)lod);
        bput_u32(out, size); bput_u32(out, row); bput_u32(out, stride);
    }
    /* Compact upload edge cases including wrap/clamp and masks. */
    for (unsigned i = 0; i < 64; i++) {
        uint8_t pix[16 * 16 * 4];
        for (unsigned k = 0; k < sizeof pix; k++) pix[k] = (uint8_t)((k * 37u + i * 11u) & 255u);
        uint32_t w = (i & 1) ? 1u : (i & 2) ? 4u : 8u;
        uint32_t h = (i & 4) ? 1u : (i & 8) ? 4u : 8u;
        uint8_t cms = (uint8_t)(i & 3u), cmt = (uint8_t)((i >> 2) & 3u);
        uint8_t masks = (uint8_t)((i >> 3) & 15u), maskt = (uint8_t)((i >> 5) & 15u);
        if ((i & 15u) == 0) masks = 15;
        if ((i & 31u) == 16) maskt = 15;
        rgds_texture_upload_compact(pix, &w, &h, cms, cmt, masks, maskt);
        bput_u32(out, w); bput_u32(out, h);
        bput(out, pix, (size_t)w * h * 4u);
    }
}

static void gen_clip_pose(struct Buf *b) {
    static const float vals[][4] = {
        {-1, -1, 0, 1}, {1, 1, 1, 1}, {-1.1f, -1.1f, -1.1f, 1}, {0, 0, -2, 1},
        {0, 0, 2, 1}, {0, 0, 0, 0}, {-1e-7f, 0, 0, 1e-7f}, {1e-5f, -1e-5f, 0, 1e-6f},
        {100, -100, 50, 0.5f}, {-0.0f, -0.0f, -0.0f, -1.0f},
        {INFINITY, 0, 0, 1}, {0, INFINITY, 0, 1}, {NAN, 0, 0, 1}, {0, 0, NAN, 1},
        {0, 0, 0, NAN}, {INFINITY, INFINITY, INFINITY, INFINITY},
        {-3.25f, 2.5f, -2.5f, 3.25f}, {3.25f, -2.5f, 2.5f, 3.25f},
        {2147483647.0f, -2147483648.0f, 1e30f, 1e30f},
    };
    uint64_t seed = UINT64_C(0x0c11f00ddeadbeef);
    for (size_t i = 0; i < sizeof vals / sizeof vals[0]; i++) {
        const float *v = vals[i];
        uint8_t oc = native_clip_outcode(v[0], v[1], v[2], v[3]);
        float fog1 = native_fog_factor(v[2], v[3], 255, 0);
        float fog2 = native_fog_factor(v[2], v[3], -128, 127);
        int depth_ok = rgds_clip_depth_ok(v[0], v[1], v[2], v[3]) ? 1 : 0;
        bput_f32(b, v[0]); bput_f32(b, v[1]); bput_f32(b, v[2]); bput_f32(b, v[3]);
        bput_u8(b, oc); bput_u8(b, (uint8_t)isfinite(fog1)); bput_u8(b, (uint8_t)isnan(fog1));
        bput_u8(b, (uint8_t)isfinite(fog2)); bput_f32(b, isfinite(fog1) ? fog1 : 0.0f);
        bput_f32(b, isfinite(fog2) ? fog2 : 0.0f); bput_u8(b, (uint8_t)depth_ok);
        for (unsigned z2o = 0; z2o < 2; z2o++)
            for (unsigned prim = 0; prim < 2; prim++)
                for (unsigned d = 0; d < 4; d++) {
                    unsigned depth = d == 0 ? 0u : d == 1 ? 0x7fffu : d == 2 ? 0x8000u : 0xffffu;
                    bput_f32(b, rgds_pose_depth(v[2], v[3], z2o != 0, prim != 0, depth));
                }
    }
    /* Pose projection/emit/intersect deterministic random cases. */
    for (unsigned i = 0; i < 128; i++) {
        uint64_t w = xorshift(&seed);
        float object[2][3] = {{ (float)((int)(w & 255) - 128) * 0.25f,
            (float)((int)((w >> 8) & 255) - 128) * 0.25f,
            (float)((int)((w >> 16) & 255) - 128) * 0.125f },
            { (float)((int)((w >> 24) & 255) - 128) * 0.25f,
              (float)((int)((w >> 32) & 255) - 128) * 0.25f,
              (float)((int)((w >> 40) & 255) - 128) * 0.125f }};
        float matrices[2][4][4];
        for (unsigned m = 0; m < 2; m++)
            for (unsigned r = 0; r < 4; r++)
                for (unsigned c = 0; c < 4; c++)
                    matrices[m][r][c] = (m == r || (m == 3 && c == 3)) ? 1.0f :
                        (float)((int)(xorshift(&seed) & 31) - 16) * 0.0625f;
        float hx = (float)((int)(w & 15) - 7) * 0.125f;
        float hy = (float)((int)((w >> 4) & 15) - 7) * 0.125f;
        float aspect = (i & 1) ? 4.0f / 3.0f : 1.0f;
        RgdsClipPoses projected;
        rgds_pose_project(projected, object, matrices, hx, hy, aspect);
        bput(b, projected, sizeof projected);
        uint16_t src[3] = { (uint16_t)(w % 2), (uint16_t)((w >> 8) % 2), UINT16_MAX };
        float canonical[4] = { 0.25f, -0.5f, 0.75f, 1.0f };
        float weight[3] = { 0.5f, 0.25f, 0.25f };
        RgdsClipPoses poses[2];
        memset(poses, 0, sizeof poses);
        memcpy(&poses[0], &projected, sizeof projected);
        memcpy(&poses[1], &projected, sizeof projected);
        RgdsClipPoses emitted;
        rgds_pose_emit(emitted, canonical, src, weight, poses, (i & 2) != 0,
            (i & 4) != 0, (unsigned)(w >> 16) & 0x7fffu);
        bput(b, emitted, sizeof emitted);
        uint8_t common[2] = { 0x3f, 0x3f };
        rgds_pose_intersect(common, poses, (uint16_t)(w & 1), 0x2a);
        bput(b, common, 2);
    }
    /* Scaled edge monotonicity/boundary and cloud replay safety. */
    for (int edge = -640; edge <= 640; edge += 1) {
        bput_i32(b, rgds_scaled_edge(edge, 320, 1024));
    }
    for (int edge = 0; edge <= 320; edge += 1) {
        bput_i32(b, rgds_scaled_edge(edge, 320, 480));
        bput_i32(b, rgds_scaled_edge(edge, 320, 640));
        bput_i32(b, rgds_scaled_edge(edge, 320, 1024));
    }
    struct RgdsClipVertex tri[3];
    float color[4] = {0.25f, 0.5f, 0.75f, 1.0f};
    for (unsigned i = 0; i < 3; i++) {
        tri[i] = (struct RgdsClipVertex){ (float)(i + 1), (float)(i * 2), 0.0f, 1.0f, color };
    }
    uint16_t cs[3] = {0, 1, 2};
    float cposes[3][2][4] = {
        {{0, 0, 0, 1}, {0, 1, 0, 1}}, {{1, 0, 0, 1}, {1, 1, 0, 1}}, {{0, 0, 0, 1}, {0, 1, 0, 1}}
    };
    bput_u8(b, (uint8_t)rgds_cloud_replay_safe(tri, cs, 3, cposes));
    tri[2].w = 0.0f;
    bput_u8(b, (uint8_t)rgds_cloud_replay_safe(tri, cs, 3, cposes));
    tri[2].w = 1.0f; float color2[4] = {0.5f, 0.5f, 0.75f, 1.0f}; tri[1].color = color2;
    bput_u8(b, (uint8_t)rgds_cloud_replay_safe(tri, cs, 3, cposes));
}

/* ---------- replay record (mock GL) ---------- */
static struct Buf rec_log;
static unsigned rec_vao_gen, rec_vbo_gen, rec_vao_bind, rec_buffer_bind;
static unsigned rec_attrib_enable, rec_attrib_ptr, rec_uploads, rec_del_vao, rec_del_vbo;
static size_t rec_upload_bytes;
static const void *rec_uploaded;
static void rgl_log(const char *op, uint32_t a, uint32_t b) {
    bput_cstr(&rec_log, op); bput_u32(&rec_log, a); bput_u32(&rec_log, b);
}
static void rgl_gen_vao(GLsizei n, GLuint *p) {
    assert(n == 1); *p = 11; rec_vao_gen++; rgl_log("gen_vao", *p, 0);
}
static void rgl_gen_vbo(GLsizei n, GLuint *p) {
    assert(n == 1); *p = 12; rec_vbo_gen++; rgl_log("gen_vbo", *p, 0);
}
static void rgl_bind_vao(GLuint id) { rec_vao_bind++; rgl_log("bind_vao", id, 0); }
static void rgl_bind_vbo(GLenum t, GLuint id) {
    assert(t == GL_ARRAY_BUFFER); rec_buffer_bind++; rgl_log("bind_vbo", id, t);
}
static void rgl_enable(GLuint i) { rec_attrib_enable++; rgl_log("enable_attrib", i, 0); }
static void rgl_attrib(GLuint i, GLint n, GLenum t, GLboolean norm, GLsizei stride, const void *off) {
    assert(n == 4 && t == GL_FLOAT && !norm && stride == 80);
    rec_attrib_ptr++; rgl_log("attrib", i, (uint32_t)(uintptr_t)off);
}
static void rgl_buffer(GLenum target, GLsizeiptr bytes, const void *p, GLenum usage) {
    assert(target == GL_ARRAY_BUFFER && usage == GL_STREAM_DRAW && p && bytes > 0);
    rec_uploaded = p; rec_upload_bytes = (size_t)bytes; rec_uploads++;
    rgl_log("buffer", (uint32_t)bytes, usage);
}
static void rgl_del_vao(GLsizei n, const GLuint *p) { assert(n == 1 && *p == 11); rec_del_vao++; rgl_log("del_vao", *p, 0); }
static void rgl_del_vbo(GLsizei n, const GLuint *p) { assert(n == 1 && *p == 12); rec_del_vbo++; rgl_log("del_vbo", *p, 0); }
static int rec_fail(const char *message, ...) { assert(message); return 0; }

static void put_batch_desc(struct Buf *b, const struct ReplayBatch *x) {
    bput_u32(b, x->program ? x->program->id : 0);
    bput_u64(b, x->program ? x->program->key : 0);
    bput_u32(b, x->program ? x->program->flags : 0);
    bput(b, x->cc.prim, 4); bput(b, x->cc.env, 4);
    bput(b, x->cc.fog, 4); bput_u32(b, x->cc.lod_frac);
    bput_u32(b, x->cc.prim_lod_frac); bput_u32(b, x->cc.alpha_ref);
    for (unsigned u = 0; u < 2; u++) {
        bput_u32(b, x->tex[u].id); bput_i32(b, x->tex[u].w); bput_i32(b, x->tex[u].h);
        bput_i32(b, x->tex[u].filter); bput_i32(b, x->tex[u].cms); bput_i32(b, x->tex[u].cmt);
        bput_u8(b, x->tex[u].constant); bput_u32(b, x->tex_slot[u]);
    }
    for (unsigned i = 0; i < 4; i++) bput_i32(b, x->vp[i]);
    for (unsigned i = 0; i < 4; i++) bput_i32(b, x->sc[i]);
    bput_u8(b, (uint8_t)x->sc_on); bput_u8(b, (uint8_t)x->blend);
    bput_u8(b, (uint8_t)x->depthtest); bput_u8(b, (uint8_t)x->depthmask);
    bput_u8(b, (uint8_t)x->decal); bput_u32(b, x->first); bput_u32(b, x->count);
    bput_u32(b, x->dither_mode); bput_i32(b, x->preview); bput_u32(b, x->skip_reason);
}
static int rec_append(struct RgdsReplayRecord *r, struct ReplayBatch batch,
                      unsigned seed, size_t n, int raw, struct RgdsRenderStats *stats) {
    float v[6 * 13], alt[6 * 8];
    for (unsigned i = 0; i < 6 * 13; i++) v[i] = (float)((seed + i * 17u) & 2047u) * 0.125f - 7.0f;
    for (unsigned i = 0; i < 6 * 8; i++) alt[i] = (float)((seed * 3u + i * 29u) & 1023u) * 0.25f - 3.0f;
    for (size_t k = 0; k < n; k++) {
        size_t base = k * 13;
        v[base + 6] = v[base + 4]; v[base + 7] = v[base + 5]; v[base + 12] = 999.0f;
    }
    if (!rgds_record_prepare_vertices(r, n, rec_fail)) return 0;
    return rgds_record_append(r, &batch, v, alt, n, 0, raw, stats, rec_fail);
}
static void gen_replay_record(struct Buf *b) {
    memset(&rec_log, 0, sizeof rec_log);
    rec_vao_gen = rec_vbo_gen = rec_vao_bind = rec_buffer_bind = 0;
    rec_attrib_enable = rec_attrib_ptr = rec_uploads = rec_del_vao = rec_del_vbo = 0;
    rec_upload_bytes = 0; rec_uploaded = NULL;
    struct ReplayBatch program_base = {0};
    struct ShaderProgram programs[4];
    memset(programs, 0, sizeof programs);
    const uint32_t base_flags = RGDS_SHADER_OPT_CC9 | SHADER_OPT_ALPHA | RGDS_SHADER_OPT_ALPHA_THRESHOLD |
        SHADER_OPT_TEX0 | SHADER_OPT_TEX1;
    uint64_t keys[4] = {
        alpha_key(CCS_PRIMA, CCS_ENVA), alpha_key(CCS_0, CCS_0),
        alpha_key(CCS_1, CCS_1), alpha_key(CCS_0, CCS_PRIMA)
    };
    for (unsigned i = 0; i < 4; i++) {
        programs[i] = (struct ShaderProgram){ .key = keys[i], .flags = base_flags,
            .id = 20 + i, .sampler_loc = {0, 1}, .prim = 0, .env = 0, .fog = 0,
            .lod = 0, .plod = 0, .blend_weight = -1, .alpha_ref = 0 };
    }
    struct ReplayBatch batch = { .program = &programs[0], .depthtest = 1, .depthmask = 1,
        .sc_on = 1, .vp = {0, 0, 320, 240}, .sc = {0, 0, 320, 240} };
    batch.tex[0] = (struct Tex){.id = 51, .w = 4, .h = 4, .cms = 1};
    batch.tex[1] = batch.tex[0];
    batch.tex_slot[0] = batch.tex_slot[1] = 7;
    batch.cc.prim[3] = 64; batch.cc.env[3] = 200; batch.cc.alpha_ref = 32;
    (void)program_base;
    struct RgdsReplayRecord r = {0};
    struct RgdsRenderStats stats = {0};
    r.census_enabled = 1;
    rgds_record_begin(&r, 1);
    assert(!rgds_record_prepare_vertices(&r, 0, rec_fail));
    assert(!rgds_record_prepare_vertices(&r, 2, rec_fail));
    assert(rec_append(&r, batch, 1, 3, 0, &stats));
    assert(rec_append(&r, batch, 2, 3, 0, &stats)); /* merge */
    struct ReplayBatch changed_tex = batch;
    changed_tex.tex[0].id = 52; changed_tex.tex[1].id = 52;
    assert(rec_append(&r, changed_tex, 3, 3, 0, &stats));
    struct ReplayBatch diff_tex = batch;
    diff_tex.tex[1].id = 99; diff_tex.tex_slot[1] = 8;
    assert(rec_append(&r, diff_tex, 4, 6, 0, &stats));
    rgds_record_logo_mark(&r, 0);
    assert(rec_append(&r, batch, 5, 3, 0, &stats));
    rgds_record_logo_mark(&r, 1);
    assert(rec_append(&r, batch, 6, 3, 0, &stats));
    r.target = 1;
    assert(rec_append(&r, batch, 7, 3, 0, &stats));
    r.target = 0;
    struct ReplayBatch empty_sc = batch;
    empty_sc.sc[2] = 0;
    assert(rec_append(&r, empty_sc, 8, 3, 0, &stats));
    struct ReplayBatch off_sc = batch;
    off_sc.sc[0] = -50; off_sc.sc[1] = -20; off_sc.sc[2] = 10; off_sc.sc[3] = 10;
    assert(rec_append(&r, off_sc, 9, 3, 0, &stats));
    struct ReplayBatch edge_sc = batch;
    edge_sc.sc[0] = 320; edge_sc.sc[1] = 0; edge_sc.sc[2] = 4; edge_sc.sc[3] = 4;
    assert(rec_append(&r, edge_sc, 10, 3, 0, &stats));
    struct ReplayBatch huge_sc = batch;
    huge_sc.sc[0] = 40000; huge_sc.sc[1] = 0; huge_sc.sc[2] = 10; huge_sc.sc[3] = 10;
    assert(rec_append(&r, huge_sc, 11, 3, 0, &stats));
    struct ReplayBatch naked_sc = batch;
    naked_sc.sc_on = 0; naked_sc.sc[2] = 0;
    assert(rec_append(&r, naked_sc, 12, 3, 0, &stats));
    /* Constant-alpha reject batch: program 1 has final alpha 0, ref 1. */
    struct ReplayBatch reject_batch = batch;
    reject_batch.program = &programs[1]; reject_batch.cc.alpha_ref = 1;
    assert(rec_append(&r, reject_batch, 13, 3, 0, &stats));
    /* Constant-alpha pass batch: program 2 final alpha 255, ref 128. */
    struct ReplayBatch pass_batch = batch;
    pass_batch.program = &programs[2]; pass_batch.cc.alpha_ref = 128;
    assert(rec_append(&r, pass_batch, 14, 3, 0, &stats));
    /* Depth-write DEC + different viewport/scissor/material. */
    struct ReplayBatch decal_batch = batch;
    decal_batch.depthmask = 0; decal_batch.decal = 1; decal_batch.blend = 1;
    decal_batch.vp[0] = -7; decal_batch.vp[1] = -11; decal_batch.vp[2] = 334; decal_batch.vp[3] = 251;
    decal_batch.sc[0] = -3; decal_batch.sc[1] = 200; decal_batch.sc[2] = 400; decal_batch.sc[3] = 100;
    assert(rec_append(&r, decal_batch, 15, 3, 0, &stats));
    struct ReplayBatch raw_batch = batch;
    raw_batch.program = &programs[3]; raw_batch.cc.fog[3] = 250;
    assert(rec_append(&r, raw_batch, 16, 3, 1, &stats));
    struct ReplayBatch quantized = raw_batch;
    quantized.cc.fog[3] = 251; /* same 5-bit fog weight: merges only if effective/raw permits */
    assert(rec_append(&r, quantized, 17, 3, 0, &stats));
    size_t used_vertices = r.nv * sizeof *r.vertices;
    size_t descriptor_bytes = r.nb * sizeof *r.batches;
    bput_u64(b, r.nv); bput_u64(b, r.nb);
    for (size_t i = 0; i < r.nb; i++) put_batch_desc(b, &r.batches[i]);
    bput(b, r.vertices, r.nv * sizeof *r.vertices);
    bput(b, &stats, sizeof stats);
    bput(b, &r.census_total, sizeof r.census_total);
    const struct rgds_gl_dispatch gl = {
        .GenVertexArrays = rgl_gen_vao, .GenBuffers = rgl_gen_vbo,
        .BindVertexArray = rgl_bind_vao, .BindBuffer = rgl_bind_vbo,
        .EnableVertexAttribArray = rgl_enable, .VertexAttribPointer = rgl_attrib,
        .BufferData = rgl_buffer, .DeleteVertexArrays = rgl_del_vao, .DeleteBuffers = rgl_del_vbo
    };
    struct RgdsRenderStats upload_stats = {0};
    rgds_record_upload(&r, &gl, &upload_stats);
    assert(!r.recording && !r.sealed);
    assert(rec_upload_bytes == used_vertices && rec_uploaded == r.vertices);
    assert(rec_attrib_ptr == 5 && rec_attrib_enable == 5);
    rgds_record_publish_sealed(&r, &upload_stats);
    bput_u64(b, upload_stats.replay_records); bput_u64(b, upload_stats.replay_upload_bytes);
    bput_u64(b, upload_stats.replay_layout_setups);
    bput_u64(b, descriptor_bytes); bput_u64(b, used_vertices);
    bput(b, rec_log.p, rec_log.n);
    /* Abort path: record then reset without publishing. */
    rgds_record_reset(&r);
    rgds_record_begin(&r, 0);
    changed_tex.sc[2] = 0;
    assert(rec_append(&r, changed_tex, 18, 3, 0, &stats));
    rgds_record_reset(&r);
    rgds_record_destroy(&r, &gl);
    bput_u64(b, rec_vao_gen); bput_u64(b, rec_vbo_gen); bput_u64(b, rec_uploads);
    bput_u64(b, rec_del_vao); bput_u64(b, rec_del_vbo);
    free(rec_log.p);
}

/* ---------- replay state (mock GL call log) ---------- */
static struct Buf st_log;
static GLuint st_active_tex, st_bound_tex[4], st_bound_sampler[2];
static int st_rect[4], st_scissor_rect[4], st_rects, st_scissors;
static GLenum st_depth, st_src, st_dst;
static int st_depthmask, st_depthfuncs, st_depthmasks, st_offsets, st_blends, st_enables, st_disables;
static GLuint st_program;
static void slog(const char *op, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    bput_cstr(&st_log, op); bput_u32(&st_log, a); bput_u32(&st_log, b);
    bput_u32(&st_log, c); bput_u32(&st_log, d);
}
static void s_use(GLuint id) { st_program = id; slog("use", id, 0, 0, 0); }
static void s_ui(GLint loc, GLint v) { slog("ui", (uint32_t)loc, (uint32_t)v, 0, 0); }
static void s_uf(GLint loc, GLfloat v) { uint32_t u; memcpy(&u, &v, 4); slog("uf", (uint32_t)loc, u, 0, 0); }
static void s_u4(GLint loc, GLfloat a, GLfloat b, GLfloat c, GLfloat d) {
    uint32_t ua, ub, uc, ud; memcpy(&ua, &a, 4); memcpy(&ub, &b, 4); memcpy(&uc, &c, 4); memcpy(&ud, &d, 4);
    slog("u4", (uint32_t)loc, ua, ub, uc); bput_u32(&st_log, ud);
}
static void s_act(GLenum e) { st_active_tex = e - GL_TEXTURE0; slog("active", st_active_tex, 0, 0, 0); }
static void s_bind(GLenum e, GLuint id) { assert(e == GL_TEXTURE_2D); st_bound_tex[st_active_tex] = id; slog("bind", st_active_tex, id, 0, 0); }
static void s_sampler(GLuint u, GLuint id) { assert(u < 2); st_bound_sampler[u] = id; slog("sampler", u, id, 0, 0); }
static void s_vp(GLint x, GLint y, GLsizei w, GLsizei h) {
    st_rect[0] = x; st_rect[1] = y; st_rect[2] = w; st_rect[3] = h; st_rects++;
    slog("viewport", (uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h);
}
static void s_scissor(GLint x, GLint y, GLsizei w, GLsizei h) {
    st_scissor_rect[0] = x; st_scissor_rect[1] = y; st_scissor_rect[2] = w; st_scissor_rect[3] = h; st_scissors++;
    slog("scissor", (uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h);
}
static void s_enable(GLenum e) { st_enables++; slog("enable", e, 0, 0, 0); }
static void s_disable(GLenum e) { st_disables++; slog("disable", e, 0, 0, 0); }
static void s_df(GLenum e) { st_depth = e; st_depthfuncs++; slog("depthfunc", e, 0, 0, 0); }
static void s_dm(GLboolean v) { st_depthmask = v; st_depthmasks++; slog("depthmask", v, 0, 0, 0); }
static void s_offset(GLfloat f, GLfloat u) {
    uint32_t a, b; memcpy(&a, &f, 4); memcpy(&b, &u, 4); st_offsets++; slog("offset", a, b, 0, 0);
}
static void s_blend(GLenum a, GLenum b) { st_src = a; st_dst = b; st_blends++; slog("blend", a, b, 0, 0); }

static void gen_replay_state(struct Buf *b) {
    memset(&st_log, 0, sizeof st_log);
    memset(st_bound_tex, 0, sizeof st_bound_tex);
    memset(st_bound_sampler, 0, sizeof st_bound_sampler);
    st_active_tex = 0; st_rects = st_scissors = 0;
    st_depthmask = st_depthfuncs = st_depthmasks = st_offsets = st_blends = 0;
    st_enables = st_disables = 0; st_program = 0;
    static struct RgdsTextureResources textures;
    static struct RgdsRenderStats stats;
    static struct ShaderProgram programs[RGDS_SHADER_INDEX_LIMIT];
    static struct ReplayScope scope;
    memset(&textures, 0, sizeof textures); memset(&stats, 0, sizeof stats);
    memset(programs, 0, sizeof programs);
    const struct rgds_gl_dispatch gl = {
        .UseProgram = s_use, .Uniform1i = s_ui, .Uniform1f = s_uf, .Uniform4f = s_u4,
        .ActiveTexture = s_act, .BindTexture = s_bind, .BindSampler = s_sampler,
        .Viewport = s_vp, .Scissor = s_scissor, .Enable = s_enable, .Disable = s_disable,
        .DepthFunc = s_df, .DepthMask = s_dm, .PolygonOffset = s_offset, .BlendFunc = s_blend
    };
    struct RgdsReplayContext ctx = { &gl, &textures, programs, &stats, 7, 0, 0, 0 };
    for (unsigned i = 0; i < 9; i++) textures.samplers[i] = 100 + i;
    struct ShaderProgram *a = &programs[0], *bprog = &programs[1], *c = &programs[2];
    *a = (struct ShaderProgram){ .id = 10, .flags = RGDS_SHADER_OPT_CC9 | SHADER_OPT_TEX0,
        .pose = 1, .dither = 2, .dither_width = 3, .decal_slope = -1, .prim = -1, .env = -1,
        .fog = -1, .lod = -1, .plod = -1, .alpha_ref = -1, .blend_weight = -1,
        .filter0 = 4, .filter1 = -1, .blend = -1 };
    *bprog = *a; bprog->id = 11; bprog->flags = RGDS_SHADER_OPT_CC9 | RGDS_SHADER_OPT_KEEP_COLOR;
    bprog->filter0 = -1;
    *c = *a; c->id = 12; c->flags = RGDS_SHADER_OPT_CC9 | RGDS_SHADER_OPT_DECAL_COMPARE |
        SHADER_OPT_ALPHA | RGDS_SHADER_OPT_ALPHA_THRESHOLD | RGDS_SHADER_OPT_BLEND_RDP5 |
        RGDS_SHADER_OPT_FOG_RDP5 | SHADER_OPT_FOG | RGDS_SHADER_OPT_FOG_PRIM;
    c->alpha_ref = 6; c->blend_weight = 7; c->decal_slope = 8;
    struct ReplayBatch first = { .program = a, .vp = {1, 2, 319, 238}, .sc = {0, 0, 320, 240},
        .sc_on = 1, .depthtest = 1, .depthmask = 1, .dither_mode = 1 };
    first.tex[0] = (struct Tex){.id = 21, .w = 4, .h = 4, .cms = 1, .cmt = 2};
    first.cc.prim[0] = 10; first.cc.env[0] = 20; first.cc.fog[0] = 30; first.cc.alpha_ref = 40;
    first.cc.fog[3] = 120; first.cc.lod_frac = 5; first.cc.prim_lod_frac = 6;
    struct ReplayBatch middle = first;
    middle.program = bprog; memset(middle.tex, 0, sizeof middle.tex);
    struct ReplayBatch again = first, changed = first;
    changed.tex[0].cms = 2;
    struct ReplayBatch two = changed;
    two.tex[1] = (struct Tex){.id = 31, .w = 4, .h = 4, .cms = 3, .cmt = 1};
    two.vp[0] = -5; two.vp[1] = -7; two.vp[2] = 350; two.vp[3] = 260;
    two.sc[0] = -100; two.sc[1] = -200; two.sc[2] = 500; two.sc[3] = 700;
    two.program = c; two.decal = 1; two.depthmask = 0; two.blend = 1; two.dither_mode = 3;
    two.cc.fog[3] = 247; two.cc.alpha_ref = 33;
    struct UpperTarget upper = { .width = 1024, .height = 768 };
    struct UpperTarget upper480 = { .width = 480, .height = 360 };
    rgds_replay_apply(&ctx, &first, NULL, 2, &upper, &scope, a, GPU_PROBE_EXACT);
    rgds_replay_apply(&ctx, &first, &first, 2, &upper, &scope, a, GPU_PROBE_EXACT);
    rgds_replay_apply(&ctx, &middle, &first, 2, &upper, &scope, bprog, GPU_PROBE_EXACT);
    rgds_replay_apply(&ctx, &again, &middle, 2, &upper, &scope, a, GPU_PROBE_EXACT);
    rgds_replay_apply(&ctx, &changed, &again, 2, &upper, &scope, a, GPU_PROBE_EXACT);
    rgds_replay_apply(&ctx, &two, &changed, 2, &upper, &scope, c, GPU_PROBE_EXACT);
    struct ReplayBatch dec_main = two;
    rgds_replay_apply(&ctx, &dec_main, &two, 2, &upper, &scope, c, GPU_PROBE_DEC_MAIN);
    rgds_replay_apply(&ctx, &first, &dec_main, 3, &upper480, &scope, a, GPU_PROBE_EXACT);
    memset(&scope, 0, sizeof scope); ctx.dither_disabled = 1; ctx.vanishing_paths = 1;
    rgds_replay_apply(&ctx, &two, NULL, 1, NULL, &scope, c, GPU_PROBE_FLAT_RGB);
    rgds_replay_invalidate_active_texture(&scope);
    rgds_replay_apply(&ctx, &two, &two, 1, NULL, &scope, c, GPU_PROBE_EXACT);
    ctx.vanishing_paths = 0; ctx.raw_registers = 1; ctx.dither_disabled = 0;
    memset(&scope, 0, sizeof scope);
    rgds_replay_apply(&ctx, &changed, NULL, 1, &upper, &scope, a, GPU_PROBE_EXACT);
    bput(b, st_log.p, st_log.n);
    bput_u64(b, stats.replay_batch_state_calls); bput_u64(b, stats.replay_uniform_revisits);
    bput_u64(b, stats.replay_texture_bind_skips); bput_u64(b, stats.replay_sampler_bind_skips);
    bput_u64(b, stats.work.quantized_fog_uniform_skips);
    bput_u64(b, stats.work.quantized_alpha_uniform_skips);
    bput_u32(b, st_rects); bput_u32(b, st_scissors); bput_u32(b, st_depthfuncs);
    bput_u32(b, st_depthmasks); bput_u32(b, st_offsets); bput_u32(b, st_blends);
    bput_u32(b, st_enables); bput_u32(b, st_disables); bput_u32(b, st_program);
    bput_u32(b, st_depth); bput_u32(b, st_src); bput_u32(b, st_dst);
    bput_u32(b, st_depthmask); bput_u32(b, st_active_tex);
    bput_u32(b, st_bound_tex[0]); bput_u32(b, st_bound_tex[1]);
    bput_u32(b, st_bound_sampler[0]); bput_u32(b, st_bound_sampler[1]);
    bput(b, st_rect, 4 * sizeof(int)); bput(b, st_scissor_rect, 4 * sizeof(int));
    free(st_log.p);
}

/* ---------- compositor (mock GL) ---------- */
static struct Buf comp_log;
static unsigned comp_active, comp_uploads, comp_first_row, comp_rows, comp_checks, comp_errors;
static unsigned comp_clears, comp_discards, comp_draws, comp_fbos, comp_overlays;
static int comp_reject_check, comp_mask_all = 1, comp_overlay_enabled;
static GLuint comp_bound, comp_program;
static int comp_viewport[4], comp_flip;
static GLuint comp_images[8], comp_programs[8];
static int comp_regions[8][4], comp_flips[8];
static int comp_fail(const char *m, ...) { assert(m); comp_errors++; return 0; }
static int comp_check(const char *w) { assert(w); comp_checks++; return !comp_reject_check; }
static void clogg(const char *op, uint32_t a, uint32_t b) { bput_cstr(&comp_log, op); bput_u32(&comp_log, a); bput_u32(&comp_log, b); }
static void c_activate(GLenum u) { assert(u == GL_TEXTURE0); comp_active++; clogg("activate", u, comp_active); }
static void c_bind(GLenum t, GLuint id) { assert(t == GL_TEXTURE_2D && id); comp_bound = id; clogg("bind", id, 0); }
static void c_upload(GLenum t, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const void *p) {
    assert(t == GL_TEXTURE_2D && !l && !x && y >= 0 && w == RGDS_W && h > 0 && y + h <= RGDS_H && f == GL_RGBA && ty == GL_UNSIGNED_BYTE && p);
    comp_uploads++; comp_first_row = (unsigned)y; comp_rows = (unsigned)h;
    clogg("upload", (uint32_t)y, (uint32_t)h);
}
static void c_fbo(GLenum t, GLuint id) { assert(t == GL_FRAMEBUFFER && !id); comp_fbos++; clogg("fbo", id, 0); }
static void c_disable(GLenum e) {
    assert(e == GL_DEPTH_TEST || e == GL_SCISSOR_TEST || e == GL_BLEND || e == GL_POLYGON_OFFSET_FILL);
    clogg("disable", e, 0);
}
static void c_vp(GLint x, GLint y, GLsizei w, GLsizei h) {
    comp_viewport[0] = x; comp_viewport[1] = y; comp_viewport[2] = w; comp_viewport[3] = h;
    clogg("viewport", (uint32_t)x, (uint32_t)y); bput_u32(&comp_log, (uint32_t)w); bput_u32(&comp_log, (uint32_t)h);
}
static void c_clear_color(GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
    assert(!r && !g && !b && a == 1);
    clogg("clear_color", 0, 0);
}
static void c_get(GLenum e, GLint *v) {
    assert(e == GL_COLOR_WRITEMASK);
    for (unsigned i = 0; i < 4; i++) v[i] = i == 3 ? comp_mask_all : 1;
    clogg("get", e, (uint32_t)comp_mask_all);
}
static void c_discard(GLenum e, GLsizei n, const GLenum *v) {
    assert(e == GL_FRAMEBUFFER && n == 1 && *v == GL_COLOR);
    comp_discards++; clogg("discard", n, *v);
}
static void c_clear(GLbitfield e) { assert(e == GL_COLOR_BUFFER_BIT); comp_clears++; clogg("clear", e, 0); }
static void c_use(GLuint id) { assert(id == 30 || id == 31); comp_program = id; clogg("use", id, 0); }
static void c_vao(GLuint id) { assert(id == 32); clogg("vao", id, 0); }
static void c_sampler(GLuint u, GLuint id) { assert(!u && !id); clogg("sampler", u, id); }
static void c_ui(GLint loc, GLint v) { assert(loc >= 0); if (loc == 1) comp_flip = v; clogg("ui", (uint32_t)loc, (uint32_t)v); }
static void c_uf(GLint loc, GLfloat v) { assert(loc == 4 && v >= 0 && v <= 1);
    uint32_t u; memcpy(&u, &v, 4); clogg("uf", (uint32_t)loc, u);
}
static void c_draw(GLenum mode, GLint first, GLsizei n) {
    assert(mode == GL_TRIANGLES && !first && n == 3 && comp_draws < 8);
    comp_images[comp_draws] = comp_bound; comp_programs[comp_draws] = comp_program;
    comp_flips[comp_draws] = comp_flip; memcpy(comp_regions[comp_draws], comp_viewport, sizeof comp_viewport);
    comp_draws++; clogg("draw", comp_draws, n);
}
int rgds_perf_overlay_compose(const struct rgds_gl_dispatch *gl, int h, int x, int y, int w, int height, GLint loc) {
    assert(gl && h > 0 && x >= 0 && y == 0 && w > 0 && height > 0 && loc == 1);
    comp_overlays++;
    if (comp_overlay_enabled) comp_flip = 1;
    return comp_overlay_enabled;
}
static void gen_compositor(struct Buf *b) {
    memset(&comp_log, 0, sizeof comp_log);
    comp_active = comp_uploads = comp_first_row = comp_rows = comp_checks = comp_errors = 0;
    comp_clears = comp_discards = comp_draws = comp_fbos = comp_overlays = 0;
    comp_reject_check = comp_mask_all = comp_overlay_enabled = 0; comp_mask_all = 1;
    comp_bound = comp_program = 0; memset(comp_viewport, 0, sizeof comp_viewport); comp_flip = 0;
    memset(comp_images, 0, sizeof comp_images); memset(comp_programs, 0, sizeof comp_programs);
    static struct RgdsCompositor c;
    static struct RgdsRenderStats stats;
    static uint8_t pixels[RGDS_W * RGDS_H * 4];
    memset(&c, 0, sizeof c); memset(&stats, 0, sizeof stats);
    for (size_t i = 0; i < sizeof pixels; i++) pixels[i] = (uint8_t)((i * 13u + 7u) & 255u);
    const struct rgds_gl_dispatch gl = {
        .ActiveTexture = c_activate, .BindTexture = c_bind, .TexSubImage2D = c_upload,
        .BindFramebuffer = c_fbo, .Disable = c_disable, .Viewport = c_vp,
        .ClearColor = c_clear_color, .GetIntegerv = c_get, .InvalidateFramebuffer = c_discard,
        .Clear = c_clear, .UseProgram = c_use, .BindVertexArray = c_vao,
        .BindSampler = c_sampler, .Uniform1i = c_ui, .Uniform1f = c_uf, .DrawArrays = c_draw
    };
    const struct RgdsComposeServices svc = { &gl, &stats, comp_fail, comp_check };
    c.bottom = 23; c.compose = 30; c.compose_plain = 31; c.cvao = 32;
    c.compose_flip = c.compose_plain_flip = 1; c.compose_dim = 2;
    c.compose_filter_mode = 3; c.compose_filter_intensity = 4;
    assert(rgds_compositor_bottom(&c, &svc, pixels));
    assert(rgds_compositor_bottom(&c, &svc, pixels));
    pixels[10 * RGDS_W * 4] = 5; pixels[12 * RGDS_W * 4 + 1] = 7;
    assert(rgds_compositor_bottom(&c, &svc, pixels));
    pixels[0] = 8; comp_reject_check = 1;
    assert(!rgds_compositor_bottom(&c, &svc, pixels) && !c.bottom_shadow_valid);
    comp_reject_check = 0;
    assert(rgds_compositor_bottom(&c, &svc, pixels));
    rgds_compositor_invalidate_bottom(&c);
    assert(rgds_compositor_bottom(&c, &svc, pixels));
    assert(!rgds_compositor_draw(&c, &svc, 22, 1, 1) && comp_errors == 1 && !comp_fbos);
    assert(rgds_compositor_draw(&c, &svc, 22, 640, 960));
    rgds_compositor_set_filter(&c, 2, 125); rgds_compositor_set_menu(&c, 1);
    comp_overlay_enabled = 1;
    assert(rgds_compositor_draw(&c, &svc, 22, 1024, 1536));
    rgds_compositor_set_filter(&c, 9, -2); rgds_compositor_set_menu(&c, 0);
    comp_overlay_enabled = 0; comp_mask_all = 0;
    assert(rgds_compositor_draw(&c, &svc, 22, 640, 960));
    comp_mask_all = 1;
    assert(rgds_compositor_draw(&c, &svc, 22, 1000, 960));
    bput(b, comp_log.p, comp_log.n);
    bput(b, &stats, sizeof stats);
    bput(b, c.bottom_shadow, sizeof c.bottom_shadow);
    bput_u32(b, comp_uploads); bput_u32(b, comp_rows); bput_u32(b, comp_first_row);
    bput_u32(b, comp_checks); bput_u32(b, comp_errors); bput_u32(b, comp_clears);
    bput_u32(b, comp_discards); bput_u32(b, comp_draws); bput_u32(b, comp_fbos);
    bput_u32(b, comp_overlays);
    for (unsigned i = 0; i < 8; i++) {
        bput_u32(b, comp_images[i]); bput_u32(b, comp_programs[i]); bput_u32(b, comp_flips[i]);
        for (unsigned j = 0; j < 4; j++) bput_i32(b, comp_regions[i][j]);
    }
    free(comp_log.p);
}

/* ---------- render targets (mock GL) ---------- */
static struct Buf rt_log;
static GLuint rt_next = 10, rt_draw_fb = 2, rt_read_fb = 3, rt_active = 1, rt_tex[3] = {4, 5, 6};
static unsigned rt_live[128], rt_kind[128], rt_attach_id[128], rt_depth_attach[128], rt_alias[128];
static unsigned rt_gen, rt_del, rt_fail_gen, rt_fail_status, rt_errors, rt_reads, rt_discarded;
static int rt_fail(const char *fmt, ...) { assert(fmt); rt_errors++; return 0; }
static int rt_check(const char *w) { assert(w); return 1; }
static GLenum rt_get_error(void) { return GL_NO_ERROR; }
static void rtlog(const char *op, uint32_t a, uint32_t b, uint32_t c) {
    bput_cstr(&rt_log, op); bput_u32(&rt_log, a); bput_u32(&rt_log, b); bput_u32(&rt_log, c);
}
static void rt_gen_names(GLsizei n, GLuint *out, unsigned k) {
    while (n--) {
        if (rt_fail_gen) { rt_fail_gen = 0; *out++ = 0; continue; }
        assert(rt_next < 128); *out = rt_next++; rt_live[*out] = 1; rt_kind[*out] = k; rt_gen++;
        rtlog("gen", *out, k, 0);
        out++;
    }
}
static void rt_gen_tex(GLsizei n, GLuint *o) { rt_gen_names(n, o, 1); }
static void rt_gen_fb(GLsizei n, GLuint *o) { rt_gen_names(n, o, 2); }
static void rt_del_names(GLsizei n, const GLuint *ids, unsigned k) {
    while (n--) {
        GLuint id = *ids++;
        if (!id) continue;
        assert(rt_live[id] && rt_kind[id] == k);
        if (k == 1)
            for (unsigned j = 10; j < rt_next; j++)
                if (rt_live[j] && rt_kind[j] == 2 && rt_attach_id[j] == id && rt_alias[j])
                    assert(!"color storage deleted before alias");
        rt_live[id] = 0; rt_del++; rtlog("del", id, k, 0);
    }
}
static void rt_del_tex(GLsizei n, const GLuint *ids) { rt_del_names(n, ids, 1); }
static void rt_del_fb(GLsizei n, const GLuint *ids) { rt_del_names(n, ids, 2); }
static void rt_bind_fb(GLenum t, GLuint id) {
    if (t == GL_FRAMEBUFFER || t == GL_DRAW_FRAMEBUFFER) rt_draw_fb = id;
    if (t == GL_FRAMEBUFFER || t == GL_READ_FRAMEBUFFER) rt_read_fb = id;
    rtlog("bind_fb", t, id, 0);
}
static void rt_get(GLenum t, GLint *v) {
    if (t == GL_DRAW_FRAMEBUFFER_BINDING) *v = (GLint)rt_draw_fb;
    else if (t == GL_READ_FRAMEBUFFER_BINDING) *v = (GLint)rt_read_fb;
    else if (t == GL_ACTIVE_TEXTURE) *v = (GLint)(GL_TEXTURE0 + rt_active);
    else { assert(t == GL_TEXTURE_BINDING_2D); *v = (GLint)rt_tex[rt_active]; }
    rtlog("get", t, (uint32_t)*v, 0);
}
static void rt_active_tex(GLenum u) { assert(u >= GL_TEXTURE0 && u <= GL_TEXTURE0 + 2); rt_active = u - GL_TEXTURE0; rtlog("active", rt_active, 0, 0); }
static void rt_bind_tex(GLenum t, GLuint id) { assert(t == GL_TEXTURE_2D); rt_tex[rt_active] = id; rtlog("bind_tex", rt_active, id, 0); }
static void rt_param(GLenum t, GLenum n, GLint v) { assert(t == GL_TEXTURE_2D && n && v); rtlog("param", t, n, (uint32_t)v); }
static void rt_image(GLenum t, GLint l, GLint internal, GLsizei w, GLsizei h, GLint border, GLenum fmt, GLenum ty, const void *data) {
    assert(t == GL_TEXTURE_2D && !l && !border && w > 0 && h > 0 && !data);
    assert((internal == GL_RGBA8 && fmt == GL_RGBA && ty == GL_UNSIGNED_BYTE) ||
           (internal == GL_DEPTH_COMPONENT24 && fmt == GL_DEPTH_COMPONENT && ty == GL_UNSIGNED_INT));
    rtlog("image", internal, (uint32_t)w, (uint32_t)h);
}
static void rt_attach_fn(GLenum t, GLenum a, GLenum tt, GLuint id, GLint l) {
    assert(t == GL_FRAMEBUFFER && tt == GL_TEXTURE_2D && !l && rt_draw_fb >= 10 && rt_live[rt_draw_fb] && rt_live[id]);
    if (a == GL_COLOR_ATTACHMENT0) rt_attach_id[rt_draw_fb] = id;
    else { assert(a == GL_DEPTH_ATTACHMENT); rt_depth_attach[rt_draw_fb] = id; }
    rtlog("attach", a, id, 0);
}
static GLenum rt_status(GLenum t) { assert(t == GL_FRAMEBUFFER); return rt_fail_status ? 0 : GL_FRAMEBUFFER_COMPLETE; }
static void rt_sampler(GLuint u, GLuint id) { assert(u == 2 && (id == 99 || !id)); rtlog("sampler", u, id, 0); }
static void rt_invalidate(GLenum t, GLsizei n, const GLenum *a) {
    assert(t == GL_FRAMEBUFFER && n == 1 && *a == GL_DEPTH_ATTACHMENT); rt_discarded++;
    rtlog("invalidate", t, n, *a);
}
static void rt_read_pixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum ty, void *out) {
    assert(x >= 0 && y >= 0 && w > 0 && h > 0 && fmt == GL_RGBA && ty == GL_UNSIGNED_BYTE && out);
    memset(out, 0, (size_t)w * h * 4); rt_reads++;
    rtlog("read", (uint32_t)x | ((uint32_t)y << 16), (uint32_t)w, (uint32_t)h);
}
static void gen_render_targets(struct Buf *b) {
    memset(&rt_log, 0, sizeof rt_log);
    rt_next = 10; rt_draw_fb = 2; rt_read_fb = 3; rt_active = 1;
    rt_tex[0] = 4; rt_tex[1] = 5; rt_tex[2] = 6;
    memset(rt_live, 0, sizeof rt_live); memset(rt_kind, 0, sizeof rt_kind);
    memset(rt_attach_id, 0, sizeof rt_attach_id); memset(rt_depth_attach, 0, sizeof rt_depth_attach);
    memset(rt_alias, 0, sizeof rt_alias);
    rt_gen = rt_del = rt_fail_gen = rt_fail_status = rt_errors = rt_reads = rt_discarded = 0;
    static struct RgdsRenderTargets t;
    static struct RgdsRenderStats stats;
    memset(&t, 0, sizeof t); memset(&stats, 0, sizeof stats);
    const struct rgds_gl_dispatch gl = {
        .GenTextures = rt_gen_tex, .DeleteTextures = rt_del_tex,
        .GenFramebuffers = rt_gen_fb, .DeleteFramebuffers = rt_del_fb,
        .BindFramebuffer = rt_bind_fb, .GetIntegerv = rt_get, .GetError = rt_get_error,
        .ActiveTexture = rt_active_tex, .BindTexture = rt_bind_tex, .TexParameteri = rt_param,
        .TexImage2D = rt_image, .FramebufferTexture2D = rt_attach_fn,
        .CheckFramebufferStatus = rt_status, .BindSampler = rt_sampler,
        .InvalidateFramebuffer = rt_invalidate, .ReadPixels = rt_read_pixels
    };
    const struct RgdsTargetServices svc = { &gl, &stats, rt_fail, rt_check };
    assert(!rgds_targets_prepare_upper(&t, &svc, 3, 640, 480));
    assert(!rgds_targets_select_upper(&t, 1) && !t.upper_selected);
    assert(rgds_targets_prepare_upper(&t, &svc, 0, 320, 240) && !rt_gen);
    rt_fail_gen = 1;
    assert(!rgds_targets_prepare_upper(&t, &svc, 1, 480, 360) && !t.upper_targets[0].fbo);
    assert(rt_draw_fb == 2 && rt_read_fb == 3 && rt_active == 1 && rt_tex[0] == 4 && !rt_gen);
    rt_fail_status = 1;
    assert(!rgds_targets_prepare_upper(&t, &svc, 1, 480, 360) && !t.upper_targets[0].fbo && rt_gen == rt_del);
    assert(rt_draw_fb == 2 && rt_read_fb == 3 && rt_active == 1 && rt_tex[0] == 4);
    rt_fail_status = 0;
    assert(rgds_targets_prepare_upper(&t, &svc, 1, 480, 360) && !t.upper_selected);
    unsigned before = rt_gen;
    assert(rgds_targets_prepare_upper(&t, &svc, 1, 480, 360) && rt_gen == before);
    assert(rgds_targets_select_upper(&t, 1) && t.upper_selected == &t.upper_targets[0] && !t.present_top);
    struct UpperTarget *upper = t.upper_selected;
    assert(rt_attach_id[upper->fbo] == upper->color && rt_depth_attach[upper->fbo] == upper->depth);
    rgds_targets_open_top(&t, &svc);
    assert(rgds_targets_open_canonical(&t, &svc));
    assert(rgds_targets_open_preview(&t, &svc));
    assert(rgds_targets_select_decal(&t, &svc, RGDS_SHADER_OPT_DECAL_COMPARE, upper, 0, 99));
    GLuint alias = t.decal_aliases[2]; rt_alias[alias] = 1;
    assert(alias && t.decal_active && rt_draw_fb == alias && rt_attach_id[alias] == upper->color &&
           !rt_depth_attach[alias] && rt_tex[2] == upper->depth);
    assert(rgds_targets_select_decal(&t, &svc, RGDS_SHADER_OPT_DECAL_COMPARE, upper, 0, 99) &&
           t.decal_aliases[2] == alias);
    rgds_targets_end_decal(&t, &svc);
    assert(!t.decal_active && rt_draw_fb == upper->fbo && !rt_tex[2] && !rt_active);
    assert(rgds_targets_select_decal(&t, &svc, RGDS_SHADER_OPT_DECAL_COMPARE, NULL, 1, 99));
    assert(t.decal_aliases[1] && t.decal_aliases[1] != alias);
    rt_alias[t.decal_aliases[1]] = 1;
    assert(rgds_targets_select_decal(&t, &svc, 0, NULL, 1, 99) && !t.decal_active && rt_draw_fb == t.preview.fbo);
    rgds_targets_discard_upper_depth(&t, &svc, upper); assert(rt_discarded == 1);
    t.keep_upper_depth = 1;
    rgds_targets_discard_upper_depth(&t, &svc, upper);
    rgds_targets_discard_upper_depth(&t, &svc, NULL); assert(rt_discarded == 1);
    rt_draw_fb = 2; rt_read_fb = 3;
    uint8_t pixel[4];
    assert(rgds_targets_read_rgba(&svc, t.fbo, 0, 0, 1, 1, pixel, "test"));
    assert(rt_draw_fb == 2 && rt_read_fb == 3 && rt_reads == 1 && stats.work.read_rgba_bytes == 4);
    assert(rgds_targets_select_upper(&t, 0) && !t.upper_selected && !t.present_top);
    rgds_targets_close_aliases_upper(&t, &svc);
    rgds_targets_close_preview(&t, &svc);
    rgds_targets_close_canonical(&t, &svc);
    assert(rt_gen == rt_del && !t.top && !t.depth && !t.preview.fbo && !t.decal_active && !rt_errors);
    bput(b, rt_log.p, rt_log.n);
    bput(b, &stats, sizeof stats);
    bput_u32(b, rt_gen); bput_u32(b, rt_del); bput_u32(b, rt_reads);
    free(rt_log.p);
}

/* ---------- texture resources / constancy (mock GL) ---------- */
static struct Buf tx_log;
static GLuint tx_next = 1, tx_active, tx_bound[2];
static unsigned tx_live[128], tx_images, tx_subs, tx_deleted, tx_generated, tx_samplers_deleted, tx_check_calls;
static int tx_fail_check, tx_errors;
static int tx_fail(const char *m, ...) { assert(m); tx_errors++; return 0; }
static int tx_check(const char *w) { assert(w); tx_check_calls++; return !tx_fail_check; }
static void txlog(const char *op, uint32_t a, uint32_t b) { bput_cstr(&tx_log, op); bput_u32(&tx_log, a); bput_u32(&tx_log, b); }
static void tx_gen(GLsizei n, GLuint *ids) {
    while (n--) { assert(tx_next < 128); *ids = tx_next++; tx_live[*ids] = 1; tx_generated++; txlog("gen", *ids, 0); ids++; }
}
static void tx_del(GLsizei n, const GLuint *ids) {
    while (n--) { assert(*ids && tx_live[*ids]); tx_live[*ids] = 0; tx_deleted++; txlog("del", *ids, 0); ids++; }
}
static void tx_active_tex(GLenum x) { assert(x == GL_TEXTURE0 || x == GL_TEXTURE0 + 1); tx_active = x - GL_TEXTURE0; txlog("active", tx_active, 0); }
static void tx_bind(GLenum t, GLuint id) { assert(t == GL_TEXTURE_2D && id && tx_live[id]); tx_bound[tx_active] = id; txlog("bind", id, tx_active); }
static void tx_param(GLenum t, GLenum n, GLint val) { assert(t == GL_TEXTURE_2D && n && val); txlog("param", t, (uint32_t)n); bput_u32(&tx_log, (uint32_t)val); }
static void tx_pixel(GLenum t, GLint val) { assert(t == GL_UNPACK_ALIGNMENT && val == 1); txlog("pixel", t, (uint32_t)val); }
static void tx_image(GLenum t, GLint l, GLint internal, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const void *p) {
    assert(t == GL_TEXTURE_2D && !l && internal == GL_RGBA8 && w > 0 && h > 0 && !b && f == GL_RGBA && ty == GL_UNSIGNED_BYTE && p);
    tx_images++; txlog("image", (uint32_t)w, (uint32_t)h);
}
static void tx_sub(GLenum t, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const void *p) {
    assert(t == GL_TEXTURE_2D && !l && !x && !y && w > 0 && h > 0 && f == GL_RGBA && ty == GL_UNSIGNED_BYTE && p);
    tx_subs++; txlog("sub", (uint32_t)w, (uint32_t)h);
}
static void tx_sampler_param(GLuint id, GLenum n, GLint v) { assert(id && n && v); txlog("sparam", id, (uint32_t)n); bput_u32(&tx_log, (uint32_t)v); }
static void tx_sampler_del(GLsizei n, const GLuint *ids) { assert(n == 9 && ids[0]); tx_del(n, ids); tx_samplers_deleted++; txlog("sdel", n, 0); }
static void tx_fill(uint8_t *p, size_t pixels, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    for (size_t i = 0; i < pixels; i++) { p[4 * i] = r; p[4 * i + 1] = g; p[4 * i + 2] = b; p[4 * i + 3] = a; }
}
static void gen_texture_resources(struct Buf *b) {
    memset(&tx_log, 0, sizeof tx_log);
    tx_next = 1; tx_active = 0; tx_bound[0] = tx_bound[1] = 0;
    memset(tx_live, 0, sizeof tx_live);
    tx_images = tx_subs = tx_deleted = tx_generated = tx_samplers_deleted = tx_check_calls = 0;
    tx_fail_check = tx_errors = 0;
    static struct RgdsTextureResources r;
    static struct RgdsRenderStats stats;
    memset(&r, 0, sizeof r); memset(&stats, 0, sizeof stats);
    const struct rgds_gl_dispatch gl = {
        .GenTextures = tx_gen, .DeleteTextures = tx_del, .GenSamplers = tx_gen,
        .DeleteSamplers = tx_sampler_del, .SamplerParameteri = tx_sampler_param,
        .ActiveTexture = tx_active_tex, .BindTexture = tx_bind, .TexParameteri = tx_param,
        .PixelStorei = tx_pixel, .TexImage2D = tx_image, .TexSubImage2D = tx_sub
    };
    const struct RgdsTextureServices svc = { &gl, &stats, tx_fail, tx_check };
    uint8_t a[16 * 16 * 4], b2[16 * 16 * 4], row[16 * 4];
    tx_fill(a, 256, 12, 34, 56, 78);
    rgds_textures_reset_selection(&r);
    assert(rgds_textures_open_samplers(&r, &svc));
    assert(rgds_textures_new(&r, &svc) == 0);
    rgds_textures_select(&r, &svc, 0, 0, 0);
    rgds_textures_upload(&r, &svc, a, 4, 4, 0);
    assert(tx_images == 1 && tx_subs == 0 && r.tex[0].constant == 0 && r.constant_uploads == 0);
    r.constant_bypass_enabled = 1;
    rgds_textures_upload(&r, &svc, a, 4, 4, 0);
    assert(tx_images == 1 && tx_subs == 1 && r.tex[0].constant == 1 && r.constant_uploads == 1);
    memcpy(b2, a, sizeof a); b2[4 * 16 - 1] ^= 1;
    rgds_textures_upload(&r, &svc, b2, 4, 4, 0);
    assert(tx_subs == 2 && r.tex[0].constant == 0 && r.constant_uploads == 1);
    tx_fill(b2, 256, 12, 34, 56, 78);
    rgds_textures_upload(&r, &svc, b2, 4, 4, 0);
    assert(r.tex[0].constant == 1 && r.constant_uploads == 2);
    struct Tex snap = rgds_textures_pin(&r, 0);
    GLuint old_id = snap.id;
    tx_fill(b2, 256, 0, 0, 0, 0);
    rgds_textures_upload(&r, &svc, b2, 4, 4, 1);
    struct Tex fresh = r.tex[0];
    assert(fresh.id != old_id && fresh.constant == 1 && snap.constant == 1);
    assert(old_id == snap.id && tx_live[old_id] && r.nr == 1);
    (void)rgds_textures_pin(&r, 0);
    memcpy(b2, a, sizeof a); b2[3] = 99;
    rgds_textures_upload(&r, &svc, b2, 4, 4, 1);
    assert(r.tex[0].id != fresh.id && r.tex[0].constant == 0 && fresh.constant == 1);
    rgds_textures_retire_record(&r, &svc, 0);
    tx_fill(row, 16, 7, 8, 9, 10);
    rgds_textures_upload(&r, &svc, row, 16, 1, 0);
    assert(r.tex[0].w == 16 && r.tex[0].h == 1 && r.tex[0].constant == 1);
    row[15 * 4 + 2] = 11;
    rgds_textures_upload(&r, &svc, row, 16, 1, 0);
    assert(r.tex[0].constant == 0);
    uint64_t uploads = r.constant_uploads;
    r.constant_bypass_enabled = 0;
    tx_fill(row, 16, 7, 8, 9, 10);
    rgds_textures_upload(&r, &svc, row, 16, 1, 0);
    assert(r.tex[0].constant == 0 && r.constant_uploads == uploads);
    /* Filter bypass predicate boundaries + wrap sampler selection. */
    struct Tex ct = {.constant = 1}, nonct = {.constant = 0};
    uint32_t cc9t0 = RGDS_SHADER_OPT_CC9 | SHADER_OPT_TEX0;
    uint32_t cc9t1 = RGDS_SHADER_OPT_CC9 | SHADER_OPT_TEX1;
    uint32_t legacy = SHADER_OPT_TEX0 | SHADER_OPT_ALPHA;
    for (unsigned en = 0; en < 2; en++) for (unsigned fl = 0; fl < 2; fl++)
        for (unsigned unit = 0; unit < 2; unit++) for (unsigned filt = 0; filt < 4; filt++) {
            uint32_t flags = fl ? cc9t0 : legacy;
            bput_u8(b, (uint8_t)rgds_texture_constant_filter_bypass(en, flags, unit, filt & 1 ? &ct : &nonct, filt));
        }
    for (unsigned cms = 0; cms < 4; cms++) for (unsigned cmt = 0; cmt < 4; cmt++) {
        rgds_textures_sampler(&r, &svc, 0, false, cms, cmt);
        bput_u8(b, (uint8_t)rgds_texture_wrap_index(cms));
        bput_i32(b, rgds_texture_wrap(cms));
        bput_u32(b, r.tile_sampler[0].filter ? 1u : 0u);
    }
    (void)cc9t1;
    rgds_textures_close_samplers(&r, &svc);
    rgds_textures_close_slots(&r, &svc);
    assert(!r.nt && tx_generated == tx_deleted && tx_samplers_deleted == 1 && !tx_errors);
    bput(b, tx_log.p, tx_log.n);
    bput(b, &stats, sizeof stats);
    bput_u32(b, tx_images); bput_u32(b, tx_subs); bput_u32(b, tx_deleted);
    bput_u32(b, tx_generated); bput_u32(b, tx_check_calls); bput_u32(b, tx_errors);
    bput_u32(b, r.constant_uploads); bput_u32(b, (uint32_t)uploads);
    free(tx_log.p);
}

/* ---------- settings / profiles / frame clock ---------- */
static void put_settings(struct Buf *b, const struct RgdsSettings *s) {
    for (int i = 0; i < RGDS_OPTION_COUNT; i++) bput_i32(b, s->value[i]);
    bput_i32(b, s->active_preset);
    for (int i = 0; i < RGDS_IMAGE_FIELDS; i++) bput_i32(b, s->custom_image[i]);
}
static void put_effective(struct Buf *b, const struct RgdsSettingsEffective *e) {
    bput_i32(b, e->resolution_preset); bput_i32(b, e->resolution_width); bput_i32(b, e->resolution_height);
    bput_u32(b, e->target_hz); bput_u32(b, e->logic_hz); bput_i32(b, e->interpolation_poses);
    bput_i32(b, e->two_panels); bput_i32(b, e->audio_first); bput_i32(b, e->budget_admission);
    bput_i32(b, e->effects_exact); bput_i32(b, e->dynamic_resolution); bput_i32(b, e->frameskip);
    bput_i32(b, e->auto_reduction); bput_i32(b, e->native_default);
    bput_cstr(b, e->profile_requested); bput_cstr(b, e->profile_effective);
}
static void clear_p3_env(void) {
    static const char *const names[] = {
        "RGDS_P3_PROFILE", "RGDS_P3_NATIVE_DEFAULT", "RGDS_P2R_AUDIO_FIRST", "RGDS_P2R_BUDGET",
        "RGDS_P2_GPU_PROBE", "RGDS_P3_SHADER_EXACT", "RGDS_P3_TEXTURE_CONST", "RGDS_P3_FALLBACK_ACTIVE"
    };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) unsetenv(names[i]);
}
static void put_profile(struct Buf *b, int id, const struct RgdsP3Profile *p) {
    bput_i32(b, id); bput_cstr(b, p->name); bput_cstr(b, p->label); bput_cstr(b, p->launcher);
    bput_cstr(b, p->description); bput_i32(b, p->resolution_preset); bput_u32(b, p->target_hz);
    bput_i32(b, p->interpolation_poses); bput_i32(b, p->two_panels);
    const struct RgdsP3Flags *f = &p->flags;
    int fields[] = { f->shader_exact, f->texture_const, f->display_kms, f->diag, f->audio_first,
        f->budget_admission, f->compose_clear, f->keep_upper_depth, f->raw_registers, f->prime_ms,
        f->gpu_probe_exact, f->sdl_fallback, f->collect_logs, f->dynamic_resolution, f->frameskip,
        f->auto_reduction };
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) bput_i32(b, fields[i]);
}
struct ClockFake {
    uint64_t now, last_logic;
    unsigned updates, poses[4], presents, discards, hidden;
    uint64_t cost_record, cost_draw, cost_swap;
};
static uint64_t cf_now(void *x) { return ((struct ClockFake *)x)->now; }
static int cf_wait(void *x, uint64_t until) { struct ClockFake *f = x; if (f->now < until) f->now = until; return 1; }
static int cf_logic(void *x) {
    struct ClockFake *f = x; if (f->updates) assert(f->now - f->last_logic >= 50000000);
    f->last_logic = f->now; f->updates++; f->now += f->cost_record; return 1;
}
static int cf_draw(void *x, unsigned n, unsigned d) {
    struct ClockFake *f = x; assert(n >= 1 && n <= 3 && d == 3);
    f->poses[n]++; f->now += f->cost_draw; return 1;
}
static int cf_present(void *x) { struct ClockFake *f = x; f->presents++; f->now += f->cost_swap; return 1; }
static void cf_discard(void *x) { ((struct ClockFake *)x)->discards++; }
static int cf_hidden(void *x) { struct ClockFake *f = x; f->hidden++; f->poses[3]++; f->now += f->cost_draw / 2; return 1; }
static void put_clock(struct Buf *b, const struct RgdsFrameClock *c) {
    uint64_t fields[] = { c->next_update_ns, c->last_draw_ns, c->logic_updates, c->canonical_draws,
        c->interpolated_draws, c->swap_requests, c->dropped_intermediates, c->late_updates,
        c->failed_canonical, c->suppressed_intermediates, c->late_intermediates,
        c->rejected_intermediates, c->budget_intermediates, c->expired_drawn_before_wait,
        c->expired_drawn_after_wait, c->owner_skips, c->owner_interrupted_intermediates,
        c->owner_interrupted_canonical, c->hidden_canonical, c->resume_at_ns,
        c->visible_canonical_fallbacks, c->present_hz, c->half_cadence, c->presentation_epoch,
        c->timing.record_ns, c->timing.draw_ns, c->timing.wait_ns, c->timing.swap_ns,
        c->timing.audio_boundary_ns, c->timing.owner_boundary_ns,
        c->timing.draw_deadline_misses, c->timing.swap_deadline_misses,
        c->timing.swap_late_ns, c->timing.overrun_updates, c->timing.overrun_ns };
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) bput_u64(b, fields[i]);
    double p95 = 0, p99 = 0;
    int ok = rgds_frame_clock_percentiles(c, &p95, &p99);
    bput_i32(b, ok); bput_f32(b, p95); bput_f32(b, p99);
}
static void gen_settings_profiles_clock(struct Buf *b) {
    clear_p3_env();
    struct RgdsSettings s;
    struct RgdsSettingsEffective e;
    rgds_settings_defaults(&s); put_settings(b, &s);
    rgds_settings_effective(&e); put_effective(b, &e);
    for (int p = -2; p <= 4; p++) {
        int w = 0, h = 0;
        int ok = rgds_settings_size(p, &w, &h);
        bput_i32(b, p); bput_i32(b, ok); bput_i32(b, w); bput_i32(b, h);
        bput_u32(b, rgds_settings_fps(p));
    }
    setenv("RGDS_P3_PROFILE", "optimized", 1);
    rgds_settings_defaults(&s); put_settings(b, &s);
    rgds_settings_effective(&e); put_effective(b, &e);
    setenv("RGDS_P3_PROFILE", "unknown", 1);
    setenv("RGDS_P2R_AUDIO_FIRST", "0", 1); setenv("RGDS_P2R_BUDGET", "1", 1);
    setenv("RGDS_P2_GPU_PROBE", "flat-rgb", 1); setenv("RGDS_P3_SHADER_EXACT", "0", 1);
    setenv("RGDS_P3_TEXTURE_CONST", "1", 1);
    rgds_settings_effective(&e); put_effective(b, &e);
    clear_p3_env();
    setenv("RGDS_P3_PROFILE", "reference", 1);
    rgds_settings_effective(&e); put_effective(b, &e);
    clear_p3_env();
    setenv("RGDS_P3_NATIVE_DEFAULT", "1", 1);
    rgds_settings_defaults(&s); put_settings(b, &s);
    rgds_settings_effective(&e); put_effective(b, &e);
    clear_p3_env();
    /* Profile table and formatting/fallback resolution. */
    for (int id = 0; id < RGDS_P3_PROFILE_COUNT; id++) {
        const struct RgdsP3Profile *p = rgds_p3_profile_by_id(id);
        assert(p);
        put_profile(b, id, p);
    }
    static const char *const names[] = { "optimized", "reference", "experimental_gles", "direct_kms",
        "max_experimental", "diagnostic", "unknown", "", NULL };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        struct RgdsP3Resolved r;
        rgds_p3_profile_resolve(names[i], (int)(i & 1), &r);
        bput_cstr(b, names[i] ? names[i] : "<null>");
        bput_i32(b, r.requested_valid); bput_i32(b, r.effective); bput_i32(b, r.fallback_used);
        bput_cstr(b, r.display_requested); bput_cstr(b, r.display_effective);
        put_profile(b, r.profile->id, r.profile);
        char line[1024];
        int n = rgds_p3_profile_format(&r, line, sizeof line);
        bput_i32(b, n); bput_cstr(b, n > 0 ? line : "");
        char tiny[2] = {'x', 'y'};
        bput_i32(b, rgds_p3_profile_format(&r, tiny, 1));
        bput_u8(b, (uint8_t)tiny[0]);
    }
    clear_p3_env();
    setenv("RGDS_P3_PROFILE", "max_experimental", 1);
    setenv("RGDS_P3_FALLBACK_ACTIVE", "1", 1);
    struct RgdsP3Resolved envr;
    rgds_p3_profile_resolve_env(&envr);
    bput_i32(b, envr.effective); bput_i32(b, envr.fallback_used);
    bput_cstr(b, envr.display_requested); bput_cstr(b, envr.display_effective);
    put_profile(b, envr.profile->id, envr.profile);
    clear_p3_env();
    /* Deterministic frame-clock schedule, no physical timing claims. */
    const struct RgdsFrameOps fops = { cf_now, cf_wait, cf_logic, cf_draw, cf_present, NULL, cf_discard, cf_hidden };
    for (unsigned hz_i = 0; hz_i < 3; hz_i++) {
        unsigned hz = hz_i == 0 ? 20 : hz_i == 1 ? 30 : 60;
        struct ClockFake f = { .now = 1000, .cost_record = 1000000, .cost_draw = 1000000, .cost_swap = 400000 };
        struct RgdsFrameClock c;
        memset(&c, 0, sizeof c);
        rgds_frame_clock_init(&c, f.now);
        rgds_frame_clock_configure(&c, hz);
        for (unsigned i = 0; i < 12; i++) assert(rgds_frame_clock_step(&c, &fops, &f));
        put_clock(b, &c);
        f.now += 5000000000ULL;
        rgds_frame_clock_resume(&c, f.now);
        for (unsigned i = 0; i < 3; i++) assert(rgds_frame_clock_step(&c, &fops, &f));
        put_clock(b, &c);
        bput_u32(b, f.updates); bput_u32(b, f.presents);
        for (unsigned i = 0; i < 4; i++) bput_u32(b, f.poses[i]);
        bput_u32(b, f.discards); bput_u32(b, f.hidden);
    }
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *dir = argv[1];
    struct Buf b = {0};
    gen_shader(&b); vec_write(dir, "shader_sources", &b); free(b.p); b = (struct Buf){0};
    gen_material_plan(&b); vec_write(dir, "material_plan", &b); free(b.p); b = (struct Buf){0};
    gen_material_key(&b); vec_write(dir, "material_key", &b); free(b.p); b = (struct Buf){0};
    gen_alpha_proof(&b); vec_write(dir, "alpha_proof", &b); free(b.p); b = (struct Buf){0};
    gen_texture_key(&b); vec_write(dir, "texture_key", &b); free(b.p); b = (struct Buf){0};
    gen_clip_pose(&b); vec_write(dir, "clip_pose", &b); free(b.p); b = (struct Buf){0};
    gen_replay_record(&b); vec_write(dir, "replay_record", &b); free(b.p); b = (struct Buf){0};
    gen_replay_state(&b); vec_write(dir, "replay_state", &b); free(b.p); b = (struct Buf){0};
    gen_compositor(&b); vec_write(dir, "compositor", &b); free(b.p); b = (struct Buf){0};
    gen_render_targets(&b); vec_write(dir, "render_targets", &b); free(b.p); b = (struct Buf){0};
    gen_texture_resources(&b); vec_write(dir, "texture_resources", &b); free(b.p); b = (struct Buf){0};
    gen_settings_profiles_clock(&b); vec_write(dir, "settings_profiles_clock", &b); free(b.p); b = (struct Buf){0};
    puts("PASS: phase3 golden fixture generated deterministic raw vectors");
    return 0;
}
