#ifndef RGDS_MATERIAL_H
#define RGDS_MATERIAL_H
#include <stdbool.h>
#include <stdint.h>
#include <PR/gbi.h>
#include "gfx_rgds_gles.h"

/* The combiner needs the alpha decision before it can report texture use.
 * Resolve texture-dependent bits separately, after that lookup. */
struct RgdsMaterial {
    uint32_t flags;
    bool blend, fog, use_alpha, test_first_alpha;
};
struct RgdsBlendCache {
    uint32_t key;
    struct RgdsBlendPlan plan;
};

static inline struct RgdsMaterial rgds_material_plan(struct RgdsBlendCache *cache,
        uint32_t high, uint32_t low, bool two_cycle, bool blend, bool use_fog,
        bool texture_edge, bool alpha_threshold, bool z_upd, bool rgba16) {
    uint32_t cycle = high & (3u << G_MDSFT_CYCLETYPE);
    bool color_cycle = cycle == G_CYC_1CYCLE || cycle == G_CYC_2CYCLE;
    /* FILL/COPY bypass the blender. The two standard fog macros
     * select different alpha sources in cycle 1 (shade or fog register). */
    use_fog = use_fog && color_cycle;
    const uint32_t fog_prim_c1 = GBL_c1((uint32_t)G_BL_CLR_FOG,G_BL_A_FOG,G_BL_CLR_IN,G_BL_1MA);
    bool fog_prim = use_fog && (low & 0xcccc0000u) == fog_prim_c1;
    unsigned alpha_mode = (low >> G_MDSFT_ALPHACOMPARE) & 3u;
    bool coverage_select = (low & ALPHA_CVG_SEL) != 0;
    uint32_t blend_flags = 0;
    bool blend_rdp5 = false;
    bool fog_rdp5 = false, shade_pattern = false;
    unsigned ad_mode = high & (3u << G_MDSFT_ALPHADITHER);
    bool ordered_alpha = ad_mode <= G_AD_NOTPATTERN;
    if (color_cycle) {
        /* Cache only blender mux and FORCE_BL: alpha compare and coverage
         * have independent state. Unsupported memory feedback stays on
         * the donor's previous approximation. */
        uint32_t blend_key = (low & (0xffff0000u | FORCE_BL)) | (two_cycle ? 1u : 0u);
        if (cache->key != blend_key) {
            cache->key = blend_key;
            cache->plan = rgds_gles_blend_plan(low, two_cycle);
        }
        const struct RgdsBlendPlan plan = cache->plan;
        if (plan.kind != RGDS_BLEND_LEGACY) {
            blend = plan.kind != RGDS_BLEND_REPLACE;
            use_fog = plan.fog != 0;
            fog_prim = plan.fog == 2;
            blend_flags = rgds_gles_blend_flags(plan);
            bool ordered_weights = RGDS_P195_CC9_ENABLED && ordered_alpha && alpha_mode != 3;
            blend_rdp5 = rgds_gles_blend_rdp5(low, plan,
                ad_mode == G_AD_DISABLE || ordered_weights);
            fog_rdp5 = two_cycle && plan.fog &&
                (ad_mode == G_AD_DISABLE || ordered_weights);
            shade_pattern = RGDS_P195_CC9_ENABLED && ordered_alpha &&
                (plan.fog == 1 || plan.kind == RGDS_BLEND_SHADE_ALPHA);
        }
    }
    uint32_t alpha_flags = rgds_gles_alpha_flags_full(color_cycle, blend && !blend_flags, texture_edge,
                                                     alpha_mode, coverage_select);
    bool use_alpha = (alpha_flags & SHADER_OPT_ALPHA) != 0;
    bool test_first_alpha;
    /* ParaLLEl-RDP shading.h: two-cycle alpha reference comes from
     * cycle zero. Start with the non-dithered, non-coverage-selected
     * threshold path; retain the final coverage rejection separately. */
    test_first_alpha = RGDS_P195_CC9_ENABLED && two_cycle && color_cycle &&
        alpha_mode == 1 && !coverage_select &&
        ((high & (3u << G_MDSFT_ALPHADITHER)) == G_AD_DISABLE ||
         (!texture_edge && (high & (3u << G_MDSFT_ALPHADITHER)) <= G_AD_NOTPATTERN));
    if (test_first_alpha) alpha_flags |= RGDS_SHADER_OPT_ALPHA_CYCLE0;
    /* Only non-coverage ordered alpha dither. This is independent
     * of G_AC_DITHER's threshold and the optional RGB555 filter. */
    if (RGDS_P195_CC9_ENABLED && color_cycle && use_alpha && !texture_edge &&
        !coverage_select && alpha_mode != 3 &&
        (high & (3u << G_MDSFT_ALPHADITHER)) <= G_AD_NOTPATTERN) {
        alpha_flags |= RGDS_SHADER_OPT_ALPHA_PATTERN;
    }
    if (shade_pattern) alpha_flags |= RGDS_SHADER_OPT_SHADE_PATTERN;
    if (alpha_flags & (RGDS_SHADER_OPT_ALPHA_PATTERN | RGDS_SHADER_OPT_SHADE_PATTERN)) {
        if (high & (1u << G_MDSFT_ALPHADITHER)) alpha_flags |= RGDS_SHADER_OPT_ALPHA_INVERT;
        if (high & (1u << G_MDSFT_RGBDITHER)) alpha_flags |= RGDS_SHADER_OPT_ALPHA_BAYER;
    }
    uint32_t cc_id1 = (use_fog ? SHADER_OPT_FOG : 0) | alpha_flags | blend_flags;
    /* Separate from blend_flags so input-alpha texture liveness is unchanged. */
    if (blend_rdp5) cc_id1 |= RGDS_SHADER_OPT_BLEND_RDP5;
    if (fog_rdp5) cc_id1 |= RGDS_SHADER_OPT_FOG_RDP5;
    /* Actor_DrawLensActors' HIDE_ACTORS pass: input factor is zero and
     * destination factor is one. Preserve memory while still executing
     * the alpha-tested depth write. Do not reinterpret other blenders. */
    const uint32_t keep_color_blender =
        GBL_c1((uint32_t)G_BL_CLR_BL,G_BL_0,G_BL_CLR_MEM,G_BL_1MA) |
        GBL_c2((uint32_t)G_BL_CLR_BL,G_BL_0,G_BL_CLR_MEM,G_BL_1MA);
    if (!two_cycle && z_upd && alpha_threshold &&
        (low & G_ZS_PRIM) && (low & FORCE_BL) &&
        (low & 0xffff0000u) == keep_color_blender)
        cc_id1 |= RGDS_SHADER_OPT_KEEP_COLOR;
    if (fog_prim) cc_id1 |= RGDS_SHADER_OPT_FOG_PRIM;
#if RGDS_P195_CC9_ENABLED
    if (color_cycle) cc_id1 |= RGDS_SHADER_OPT_CC9;
#elif RGDS_P1_CC8_REFERENCE_ENABLED
    if (color_cycle) cc_id1 |= RGDS_SHADER_OPT_CC8_REFERENCE;
#endif
    if (color_cycle && !blend && rgba16) cc_id1 |= RGDS_SHADER_OPT_RGB555;
    return (struct RgdsMaterial){cc_id1,blend,use_fog,use_alpha,test_first_alpha};
}

static inline uint32_t rgds_material_flags(struct RgdsMaterial material, uint32_t usage,
        uint32_t high, uint32_t low, bool rgba16) {
    uint32_t cycle = high & (3u << G_MDSFT_CYCLETYPE);
    bool color_cycle = cycle == G_CYC_1CYCLE || cycle == G_CYC_2CYCLE;
    unsigned alpha_mode = (low >> G_MDSFT_ALPHACOMPARE) & 3u;
    uint32_t cc_id1 = material.flags | (usage & (SHADER_OPT_TEX0 | SHADER_OPT_TEX1));
    /* RDP COPY mode tests the source texel's alpha bit for RGBA16
     * writes; the blend-color threshold register is not involved.
     * Keep COPY/FILL separate from the color-cycle combiner tests. */
    if (cycle == G_CYC_COPY && alpha_mode == 1 &&
        rgba16 && (cc_id1 & SHADER_OPT_TEX0))
        cc_id1 |= RGDS_SHADER_OPT_COPY_ALPHA;
    if ((cc_id1 & (SHADER_OPT_TEX0 | SHADER_OPT_TEX1)) && color_cycle &&
        (high & (3u << G_MDSFT_TEXTFILT)) == G_TF_AVERAGE &&
        (high & (7u << G_MDSFT_TEXTCONV)) == G_TC_FILT)
        cc_id1 |= RGDS_SHADER_OPT_MID_TEXEL;
    /* Match Miyoo gfx_tri.c: without texture perspective correction,
     * the screen-space reciprocal-W interpolation factor is one. */
    if ((cc_id1 & (SHADER_OPT_TEX0 | SHADER_OPT_TEX1)) &&
        (high & (1u << G_MDSFT_TEXTPERSP)) == G_TP_NONE)
        cc_id1 |= RGDS_SHADER_OPT_AFFINE_UV;
    return cc_id1;
}
#endif
