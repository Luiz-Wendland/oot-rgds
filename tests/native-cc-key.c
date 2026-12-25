#include "rgds_cc_key.h"

extern void exit(int) __attribute__((noreturn));

static uint8_t slot(uint64_t key, unsigned cycle, unsigned ch, unsigned j) {
    return (uint8_t)((key >> (cycle * 32 + ch * 16 + j * 4)) & 15u);
}

static uint64_t pack(uint32_t c0rA, uint32_t c0rB, uint32_t c0rC, uint32_t c0rD,
                     uint32_t c0aA, uint32_t c0aB, uint32_t c0aC, uint32_t c0aD,
                     uint32_t c1rA, uint32_t c1rB, uint32_t c1rC, uint32_t c1rD,
                     uint32_t c1aA, uint32_t c1aB, uint32_t c1aC, uint32_t c1aD) {
    uint32_t w0 = (c0rA << 20) | (c0rC << 15) | (c0aA << 12) | (c0aC << 9) |
                  (c1rA << 5) | c1rC;
    uint32_t w1 = (c0rB << 28) | (c0rD << 15) | (c0aB << 12) | (c0aD << 9) |
                  (c1rB << 24) | (c1rD << 6) | (c1aA << 21) | (c1aC << 18) |
                  (c1aB << 3) | c1aD;
    return ((uint64_t)(w0 & 0xFFFFFFu) << 32) | w1;
}

static int check_sources(void) {
    if (rgds_cc_rgb_src(G_CCMUX_COMBINED, 0) != CCS_COMB) return 1;
    if (rgds_cc_rgb_src(G_CCMUX_TEXEL0, 0) != CCS_TEX0) return 2;
    if (rgds_cc_rgb_src(G_CCMUX_TEXEL1, 0) != CCS_TEX1) return 3;
    if (rgds_cc_rgb_src(G_CCMUX_PRIMITIVE, 0) != CCS_PRIM) return 4;
    if (rgds_cc_rgb_src(G_CCMUX_SHADE, 0) != CCS_SHADE) return 5;
    if (rgds_cc_rgb_src(G_CCMUX_ENVIRONMENT, 0) != CCS_ENV) return 6;
    if (rgds_cc_rgb_src(6, 0) != CCS_1) return 7;
    if (rgds_cc_rgb_src(6, 1) != CCS_0) return 8;
    if (rgds_cc_rgb_src(6, 2) != CCS_0) return 9;
    if (rgds_cc_rgb_src(6, 3) != CCS_1) return 10;
    if (rgds_cc_rgb_src(7, 0) != CCS_0) return 11;
    if (rgds_cc_rgb_src(7, 1) != CCS_0) return 12;
    if (rgds_cc_rgb_src(7, 2) != CCS_COMBA) return 13;
    if (rgds_cc_rgb_src(7, 3) != CCS_0) return 14;
    if (rgds_cc_rgb_src(G_CCMUX_TEXEL0_ALPHA, 2) != CCS_TEX0A) return 15;
    if (rgds_cc_rgb_src(G_CCMUX_TEXEL0_ALPHA, 1) != CCS_0) return 16;
    if (rgds_cc_rgb_src(G_CCMUX_TEXEL1_ALPHA, 2) != CCS_TEX1A) return 17;
    if (rgds_cc_rgb_src(G_CCMUX_PRIMITIVE_ALPHA, 2) != CCS_PRIMA) return 18;
    if (rgds_cc_rgb_src(G_CCMUX_SHADE_ALPHA, 2) != CCS_SHADEA) return 19;
    if (rgds_cc_rgb_src(G_CCMUX_ENV_ALPHA, 2) != CCS_ENVA) return 20;
    if (rgds_cc_rgb_src(G_CCMUX_LOD_FRACTION, 2) != CCS_LODF) return 21;
    if (rgds_cc_rgb_src(G_CCMUX_PRIM_LOD_FRAC, 2) != CCS_PRIMLODF) return 22;
    if (rgds_cc_rgb_src(31, 2) != CCS_0) return 23;

    if (rgds_cc_alpha_src(0, 0) != CCS_COMB) return 24;
    if (rgds_cc_alpha_src(0, 2) != CCS_LODF) return 25;
    if (rgds_cc_alpha_src(G_ACMUX_TEXEL0, 0) != CCS_TEX0) return 26;
    if (rgds_cc_alpha_src(G_ACMUX_TEXEL1, 0) != CCS_TEX1) return 27;
    if (rgds_cc_alpha_src(G_ACMUX_PRIMITIVE, 0) != CCS_PRIM) return 28;
    if (rgds_cc_alpha_src(G_ACMUX_SHADE, 0) != CCS_SHADE) return 29;
    if (rgds_cc_alpha_src(G_ACMUX_ENVIRONMENT, 0) != CCS_ENV) return 30;
    if (rgds_cc_alpha_src(6, 0) != CCS_1) return 31;
    if (rgds_cc_alpha_src(6, 2) != CCS_PRIMLODF) return 32;
    if (rgds_cc_alpha_src(7, 0) != CCS_0) return 33;
    return 0;
}

static int check_1cycle(void) {
    /* The 1-cycle combiner reads the second mux set; cycle-0 fields are
     * intentionally contradictory to prove they are ignored. */
    uint64_t cm = pack(G_CCMUX_COMBINED, G_CCMUX_COMBINED, G_CCMUX_COMBINED, G_CCMUX_COMBINED,
                       0, 0, 0, 0,
                       G_CCMUX_TEXEL1, G_CCMUX_SHADE, G_CCMUX_PRIMITIVE, G_CCMUX_TEXEL0,
                       G_ACMUX_TEXEL0, G_ACMUX_TEXEL1, G_ACMUX_SHADE, G_ACMUX_PRIMITIVE);
    uint64_t k = rgds_cc_key(cm, false, true, false);
    if (slot(k, 0, 0, 0) != CCS_TEX0) return 1;
    if (slot(k, 0, 0, 1) != CCS_SHADE) return 2;
    if (slot(k, 0, 0, 2) != CCS_PRIM) return 3;
    if (slot(k, 0, 0, 3) != CCS_TEX0) return 4;
    /* TEXEL1 aliases TEXEL0, making A == B and collapsing (A-A)*C+D to D. */
    if (slot(k, 0, 1, 0) != CCS_0) return 5;
    if (slot(k, 0, 1, 1) != CCS_0) return 6;
    if (slot(k, 0, 1, 2) != CCS_0) return 7;
    if (slot(k, 0, 1, 3) != CCS_PRIM) return 8;
    for (unsigned ch = 0; ch < 2; ch++) {
        if (slot(k, 1, ch, 0) != CCS_0 || slot(k, 1, ch, 1) != CCS_0 ||
            slot(k, 1, ch, 2) != CCS_0 || slot(k, 1, ch, 3) != CCS_COMB) return 9;
    }
    return 0;
}

static int check_2cycle(void) {
    uint64_t cm = pack(G_CCMUX_SHADE, G_CCMUX_PRIMITIVE, G_CCMUX_TEXEL0, G_CCMUX_0,
                       G_ACMUX_TEXEL0, G_ACMUX_PRIMITIVE, G_ACMUX_SHADE, G_ACMUX_TEXEL1,
                       G_CCMUX_COMBINED, G_CCMUX_TEXEL1, G_CCMUX_SHADE, G_CCMUX_ENVIRONMENT,
                       G_ACMUX_COMBINED, G_ACMUX_TEXEL0, G_ACMUX_PRIMITIVE, G_ACMUX_0);
    uint64_t k = rgds_cc_key(cm, true, true, true);
    const uint8_t expect[2][2][4] = {
        { { CCS_SHADE, CCS_PRIM, CCS_TEX0, CCS_0 },
          { CCS_TEX0, CCS_PRIM, CCS_SHADE, CCS_TEX1 } },
        { { CCS_COMB, CCS_TEX0, CCS_SHADE, CCS_ENV },
          { CCS_COMB, CCS_TEX1, CCS_PRIM, CCS_0 } },
    };
    for (unsigned c = 0; c < 2; c++)
        for (unsigned ch = 0; ch < 2; ch++)
            for (unsigned j = 0; j < 4; j++)
                if (slot(k, c, ch, j) != expect[c][ch][j]) return 1;

    /* Cycle-1 alpha references COMB, so cycle-0 alpha stays even when
     * test_first_alpha is false, and cycle-1 RGB uses COMB. */
    k = rgds_cc_key(cm, true, true, false);
    if (slot(k, 0, 1, 0) != CCS_TEX0 || slot(k, 0, 1, 1) != CCS_PRIM ||
        slot(k, 0, 1, 2) != CCS_SHADE || slot(k, 0, 1, 3) != CCS_TEX1) return 2;
    if (slot(k, 0, 0, 0) != CCS_SHADE) return 3; /* cycle-1 RGB uses COMB */

    /* test_first_alpha keeps or drops an otherwise unused cycle-0 alpha
     * when cycle 1 references neither COMB nor COMBINA. */
    uint64_t cm4 = pack(G_CCMUX_SHADE, G_CCMUX_PRIMITIVE, G_CCMUX_TEXEL0, G_CCMUX_0,
                        G_ACMUX_TEXEL0, G_ACMUX_PRIMITIVE, G_ACMUX_SHADE, G_ACMUX_TEXEL1,
                        G_CCMUX_TEXEL1, G_CCMUX_SHADE, G_CCMUX_PRIMITIVE, G_CCMUX_0,
                        G_ACMUX_TEXEL0, G_ACMUX_TEXEL1, G_ACMUX_PRIMITIVE, G_ACMUX_0);
    k = rgds_cc_key(cm4, true, true, true);
    if (slot(k, 0, 0, 0) != CCS_0 || slot(k, 0, 1, 0) != CCS_TEX0) return 3;
    k = rgds_cc_key(cm4, true, true, false);
    for (unsigned j = 0; j < 4; j++) {
        if (slot(k, 0, 0, j) != CCS_0 || slot(k, 0, 1, j) != CCS_0) return 3;
    }
    if (slot(k, 1, 0, 0) != CCS_TEX0 || slot(k, 1, 1, 0) != CCS_TEX1) return 3;

    /* Unused cycle-0 RGB is cleared while cycle-0 alpha survives. */
    uint64_t cm2 = pack(G_CCMUX_SHADE, G_CCMUX_SHADE, G_CCMUX_TEXEL0, G_CCMUX_PRIMITIVE,
                        G_ACMUX_TEXEL0, G_ACMUX_PRIMITIVE, G_ACMUX_TEXEL0, G_ACMUX_PRIMITIVE,
                        G_CCMUX_TEXEL1, G_CCMUX_SHADE, G_CCMUX_COMBINED_ALPHA, G_CCMUX_0,
                        G_ACMUX_0, G_ACMUX_TEXEL0, G_ACMUX_SHADE, G_ACMUX_PRIMITIVE);
    k = rgds_cc_key(cm2, true, false, false);
    /* Cycle-1 RGB samples COMBINA in its C slot, keeping cycle-0 alpha
     * even with alpha unused. Cycle-0 RGB is still unused and cleared. */
    for (unsigned j = 0; j < 4; j++) {
        if (slot(k, 0, 0, j) != CCS_0) return 4;
    }
    const uint8_t keep[4] = { CCS_TEX0, CCS_PRIM, CCS_TEX0, CCS_PRIM };
    for (unsigned j = 0; j < 4; j++)
        if (slot(k, 0, 1, j) != keep[j]) return 5;
    if (slot(k, 1, 0, 0) != CCS_TEX0 || slot(k, 1, 0, 1) != CCS_SHADE ||
        slot(k, 1, 0, 2) != CCS_COMBA || slot(k, 1, 0, 3) != CCS_0) return 6;
    if (slot(k, 1, 1, 0) != CCS_0 || slot(k, 1, 1, 1) != CCS_0 ||
        slot(k, 1, 1, 2) != CCS_0 || slot(k, 1, 1, 3) != CCS_1) return 7;

    /* Without a live cycle-0 alpha input, !use_alpha forces both cycles
     * to the opaque pass-through. */
    uint64_t cm3 = pack(0, 0, 0, 0, 0, 0, 0, 0,
                        G_CCMUX_TEXEL1, G_CCMUX_SHADE, G_CCMUX_PRIMITIVE, G_CCMUX_0,
                        G_ACMUX_TEXEL0, G_ACMUX_SHADE, G_ACMUX_PRIMITIVE, G_ACMUX_0);
    k = rgds_cc_key(cm3, true, false, false);
    if (slot(k, 0, 0, 3) != CCS_0) return 8;
    if (slot(k, 0, 1, 0) != 0 || slot(k, 0, 1, 3) != CCS_1) return 9;
    if (slot(k, 1, 1, 0) != 0 || slot(k, 1, 1, 3) != CCS_COMB) return 10;
    if (slot(k, 1, 0, 0) != CCS_TEX0 || slot(k, 1, 0, 1) != CCS_SHADE ||
        slot(k, 1, 0, 2) != CCS_PRIM || slot(k, 1, 0, 3) != CCS_0) return 11;
    return 0;
}

static int check_usage(void) {
    uint64_t k = 0;
    k |= (uint64_t)CCS_TEX0 << (0 * 4);
    k |= (uint64_t)CCS_TEX1A << (1 * 4);
    k |= (uint64_t)CCS_PRIM << (5 * 4);
    k |= (uint64_t)CCS_SHADE << (15 * 4);
    uint32_t u = rgds_cc_usage(k);
    uint32_t expected = SHADER_OPT_TEX0 | SHADER_OPT_TEX1 |
        (1u << (8 + CCS_PRIM)) | (1u << (8 + CCS_SHADE)) | (1u << (8 + CCS_0));
    if (u != expected) return 1;
    if (rgds_cc_usage(0) != (1u << (8 + CCS_0))) return 2; /* 16 zero slots OR together */
    (void)rgds_cc_refs;
    if (rgds_cc_refs((const uint8_t[4]){CCS_0, CCS_1, CCS_TEX0, CCS_PRIM}, CCS_TEX0, CCS_PRIM) != true) return 3;
    if (rgds_cc_refs((const uint8_t[4]){CCS_0, CCS_1, CCS_0, CCS_0}, CCS_TEX0, CCS_PRIM) != false) return 4;
    return 0;
}

int main(void) {
    int rc;
    if ((rc = check_sources())) return 10 + rc;
    if ((rc = check_1cycle())) return 30 + rc;
    if ((rc = check_2cycle())) return 50 + rc;
    if ((rc = check_usage())) return 80 + rc;
    return 0;
}
