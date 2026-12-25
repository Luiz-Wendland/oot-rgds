#ifndef RGDS_CC_KEY_H
#define RGDS_CC_KEY_H
#include <stdbool.h>
#include <stdint.h>
#include <PR/gbi.h>
#include "gfx_cc.h"

/* Combiner key policy extracted from gfx_pc.c. The backend key packs
 * every A/B/C/D source of both cycles and channels; these helpers only
 * decode the raw RDP mux words and preserve the donor/3DS rules. */
static inline uint8_t rgds_cc_rgb_src(uint32_t v, int slot) {
    switch (v) {
        case G_CCMUX_COMBINED: return CCS_COMB;
        case G_CCMUX_TEXEL0: return CCS_TEX0;
        case G_CCMUX_TEXEL1: return CCS_TEX1;
        case G_CCMUX_PRIMITIVE: return CCS_PRIM;
        case G_CCMUX_SHADE: return CCS_SHADE;
        case G_CCMUX_ENVIRONMENT: return CCS_ENV;
        case 6: return (slot == 0 || slot == 3) ? CCS_1 : CCS_0; /* B: key center, C: key scale */
        case 7: return slot == 2 ? CCS_COMBA : CCS_0;          /* A: noise, B: K4, D: zero */
    }
    if (slot == 2) {
        switch (v) {
            case G_CCMUX_TEXEL0_ALPHA: return CCS_TEX0A;
            case G_CCMUX_TEXEL1_ALPHA: return CCS_TEX1A;
            case G_CCMUX_PRIMITIVE_ALPHA: return CCS_PRIMA;
            case G_CCMUX_SHADE_ALPHA: return CCS_SHADEA;
            case G_CCMUX_ENV_ALPHA: return CCS_ENVA;
            case G_CCMUX_LOD_FRACTION: return CCS_LODF;
            case G_CCMUX_PRIM_LOD_FRAC: return CCS_PRIMLODF;
        }
    }
    return CCS_0;
}

static inline uint8_t rgds_cc_alpha_src(uint32_t v, int slot) {
    switch (v) {
        case 0: return slot == 2 ? CCS_LODF : CCS_COMB;
        case G_ACMUX_TEXEL0: return CCS_TEX0;
        case G_ACMUX_TEXEL1: return CCS_TEX1;
        case G_ACMUX_PRIMITIVE: return CCS_PRIM;
        case G_ACMUX_SHADE: return CCS_SHADE;
        case G_ACMUX_ENVIRONMENT: return CCS_ENV;
        case 6: return slot == 2 ? CCS_PRIMLODF : CCS_1;
    }
    return CCS_0;
}

static inline bool rgds_cc_refs(const uint8_t s[4], uint8_t a, uint8_t b) {
    for (int i = 0; i < 4; i++) {
        if (s[i] == a || s[i] == b) return true;
    }
    return false;
}

static inline uint64_t rgds_cc_key(uint64_t combine_mode, bool two_cycle,
                                   bool use_alpha, bool test_first_alpha) {
    uint32_t w0 = (uint32_t)(combine_mode >> 32), w1 = (uint32_t)combine_mode;
    const uint32_t m[2][2][4] = {
        { { (w0 >> 20) & 0xF, (w1 >> 28) & 0xF, (w0 >> 15) & 0x1F, (w1 >> 15) & 7 },
          { (w0 >> 12) & 7, (w1 >> 12) & 7, (w0 >> 9) & 7, (w1 >> 9) & 7 } },
        { { (w0 >> 5) & 0xF, (w1 >> 24) & 0xF, w0 & 0x1F, (w1 >> 6) & 7 },
          { (w1 >> 21) & 7, (w1 >> 3) & 7, (w1 >> 18) & 7, w1 & 7 } },
    };
    uint8_t s[2][2][4];
    for (int c = 0; c < 2; c++) {
        for (int ch = 0; ch < 2; ch++) {
            uint8_t* t = s[c][ch];
            for (int j = 0; j < 4; j++) {
                /* The RDP's 1-cycle combiner uses the second mux set
                 * (Miyoo gfx_tri.c uses comb.cy[1]). Map it to the
                 * backend's first evaluation, followed by pass-through.
                 * Retain the donor's existing TEXEL1 alias policy. */
                const int mux_cycle = two_cycle ? c : 1;
                t[j] = ch ? rgds_cc_alpha_src(m[mux_cycle][ch][j], j)
                          : rgds_cc_rgb_src(m[mux_cycle][ch][j], j);
                if (!two_cycle) { /* 1-cycle: TEXEL1 reads the same texel as TEXEL0 (libultraship) */
                    t[j] = t[j] == CCS_TEX1 ? CCS_TEX0 : t[j] == CCS_TEX1A ? CCS_TEX0A : t[j];
                    /* Like Miyoo, no previous-pixel combiner recurrence. */
                    if (t[j] == CCS_COMB || t[j] == CCS_COMBA) t[j] = CCS_0;
                } else if (c == 1) { /* the 2nd cycle sees the next tile: TEXEL0 <-> TEXEL1 */
                    static const uint8_t sw[16] = { 0, 1, CCS_TEX1, CCS_TEX0, CCS_TEX1A, CCS_TEX0A, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
                    t[j] = sw[t[j]];
                } else if (t[j] == CCS_COMB || t[j] == CCS_COMBA) {
                    t[j] = CCS_0; /* cycle 0 COMBINED: previous pixel's result, unused by OoT */
                }
            }
            if (t[0] == t[1] || t[2] == CCS_0) { /* (A-A)*C+D, (A-B)*0+D -> D */
                t[0] = t[1] = t[2] = CCS_0;
            }
        }
    }
    if (!two_cycle) {
        for (int ch = 0; ch < 2; ch++) {
            s[1][ch][0] = s[1][ch][1] = s[1][ch][2] = CCS_0;
            s[1][ch][3] = CCS_COMB;
        }
    } else {
        if (!rgds_cc_refs(s[1][0], CCS_COMB, CCS_COMB)) { /* cycle-0 RGB unused */
            s[0][0][0] = s[0][0][1] = s[0][0][2] = s[0][0][3] = CCS_0;
        }
        if (!test_first_alpha && !rgds_cc_refs(s[1][0], CCS_COMBA, CCS_COMBA) && !rgds_cc_refs(s[1][1], CCS_COMB, CCS_COMB)) { /* cycle-0 alpha */
            s[0][1][0] = s[0][1][1] = s[0][1][2] = s[0][1][3] = CCS_0;
        }
    }
    if (!use_alpha) { /* alpha unused (no blending, no alpha test): constant 1 */
        /* Final alpha is dead, but cycle-0 alpha can be live RGB input.
         * Keep its entire expression (including texture dependencies).
         * Only cycle-1 alpha becomes opaque in that case. */
        if (two_cycle && rgds_cc_refs(s[1][0], CCS_COMBA, CCS_COMBA)) {
            s[1][1][0] = s[1][1][1] = s[1][1][2] = CCS_0;
            s[1][1][3] = CCS_1;
        } else {
            s[0][1][0] = s[0][1][1] = s[0][1][2] = CCS_0;
            s[0][1][3] = CCS_1;
            s[1][1][0] = s[1][1][1] = s[1][1][2] = CCS_0;
            s[1][1][3] = CCS_COMB;
        }
    }
    uint64_t key = 0;
    for (int c = 0; c < 2; c++) {
        for (int ch = 0; ch < 2; ch++) {
            for (int j = 0; j < 4; j++) {
                key |= (uint64_t)s[c][ch][j] << (c * 32 + ch * 16 + j * 4);
            }
        }
    }
    return key;
}

static inline uint32_t rgds_cc_usage(uint64_t key) {
    uint32_t u = 0;
    for (int i = 0; i < 16; i++) {
        uint8_t v = (key >> (i * 4)) & 0xF;
        if (v == CCS_TEX0 || v == CCS_TEX0A) {
            u |= SHADER_OPT_TEX0;
        } else if (v == CCS_TEX1 || v == CCS_TEX1A) {
            u |= SHADER_OPT_TEX1;
        } else {
            u |= 1u << (8 + v);
        }
    }
    return u;
}
#endif
