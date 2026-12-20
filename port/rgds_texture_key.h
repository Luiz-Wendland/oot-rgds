#ifndef RGDS_TEXTURE_KEY_H
#define RGDS_TEXTURE_KEY_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <PR/gbi.h>

/* Pure cache identity and upload-shape policy for the donor texture cache.
 * Runtime GL uploads, TMEM snapshots and tile descriptors stay in gfx_pc.c. */

/* Bytes spanned by a cached source region. A tile row has source_stride
 * bytes between rows while only row bytes belong to the cache key. */
static inline uint64_t rgds_texture_extent(uint32_t size_bytes, uint32_t row, uint32_t stride) {
    if (row && stride && row != stride && size_bytes >= row)
        return (uint64_t)(size_bytes / row - 1) * stride + row;
    return size_bytes;
}

/* Range overlap for cache invalidation. Address 0 and 1 are sentinels;
 * saturating endpoints preserve the whole-address-space overflow case. */
static inline bool rgds_texture_range_hit(uintptr_t addr, uint32_t size_bytes,
                                          uint32_t row, uint32_t stride,
                                          uintptr_t start, uintptr_t end) {
    uintptr_t b = addr + (uintptr_t)rgds_texture_extent(size_bytes, row, stride);
    if (b < addr) b = UINTPTR_MAX;
    return addr > 1 && addr < end && start < b;
}

/* MIRROR+CLAMP repeats only within the tile span, so the span belongs to
 * the cache key on those axes. Other axes keep the plain sampler flags. */
static inline uint32_t rgds_texture_mirror_key(uint8_t cms, uint8_t cmt,
                                               uint32_t uls, uint32_t ult,
                                               uint32_t lrs, uint32_t lrt) {
    uint32_t s = (cms & (G_TX_MIRROR | G_TX_CLAMP)) == (G_TX_MIRROR | G_TX_CLAMP);
    uint32_t t = (cmt & (G_TX_MIRROR | G_TX_CLAMP)) == (G_TX_MIRROR | G_TX_CLAMP);
    uint32_t ds = lrs >= uls ? lrs - uls : 0;
    uint32_t dt = lrt >= ult ? lrt - ult : 0;
    return s | (t << 1) | (s ? (ds & 0xfff) << 2 : 0) |
           (t ? (dt & 0xfff) << 14 : 0);
}

/* Effective repeat periods: clamped axes do not repeat, so their mask
 * is ignored. The loaded tile bank is selected by the tile's TMEM slot. */
static inline uint8_t rgds_texture_wrap_masks(uint8_t cms, uint8_t cmt,
                                              uint8_t masks, uint8_t maskt) {
    return ((cms & G_TX_CLAMP) ? 0 : (masks & 15)) |
           (((cmt & G_TX_CLAMP) ? 0 : (maskt & 15)) << 4);
}

static inline uint32_t rgds_texture_load_pitch(unsigned tmem,
                                               uint32_t pitch_low, uint32_t pitch_high) {
    return tmem != 0 ? pitch_high : pitch_low;
}

static inline bool rgds_texture_tlut_ia16(uint32_t fmt, uint32_t other_mode_h) {
    return fmt == G_IM_FMT_CI &&
           (other_mode_h & (3u << G_MDSFT_TEXTLUT)) == G_TT_IA16;
}

/* Number of TLUT entries that participate in a CI texture identity. */
static inline unsigned rgds_texture_palette_count(uint32_t fmt, uint32_t siz) {
    if (fmt != G_IM_FMT_CI) return 0;
    return siz == G_IM_SIZ_4b ? 16u : 256u;
}

static inline uint32_t rgds_texture_palette_offset(uint32_t fmt, uint32_t siz, uint8_t palette) {
    if (fmt != G_IM_FMT_CI) return 0;
    return siz == G_IM_SIZ_4b ? (palette & 15u) * 16u : 0;
}

/* CI texel expansion; IA16 uses one byte for luminance and one for alpha. */
static inline void rgds_texture_decode_ci(uint8_t rgba[4], bool tlut_ia16, uint16_t value) {
    if (tlut_ia16) {
        rgba[0] = rgba[1] = rgba[2] = (uint8_t)(value >> 8);
        rgba[3] = (uint8_t)value;
    } else {
        unsigned r = value >> 11, g = (value >> 6) & 31u, b = (value >> 1) & 31u;
        rgba[0] = (uint8_t)((r << 3) | (r >> 2));
        rgba[1] = (uint8_t)((g << 3) | (g >> 2));
        rgba[2] = (uint8_t)((b << 3) | (b >> 2));
        rgba[3] = (value & 1u) ? 255u : 0u;
    }
}

/* Keep the donor integer-aligned HUD shortcut, but fractional S/T or
 * shifted tile coordinates still require the RDP filter. */
static inline bool rgds_texture_rect_one_to_one(bool aligned, uint32_t uls, uint32_t ult,
                                                uint8_t shifts, uint8_t shiftt) {
    return aligned && !(uls & 31u) && !(ult & 31u) && !shifts && !shiftt;
}

/* ParaLLEl-RDP compute_lod_2cycle: no dynamic mip selection and level 0
 * (or a rectangle) always yields 255, including magnification. */
static inline bool rgds_texture_lod_force_max(uint32_t other_mode_h, bool drawing_rect,
                                              uint8_t texture_level) {
    return !(other_mode_h & ((1u << G_MDSFT_TEXTLOD) | (3u << G_MDSFT_TEXTDETAIL))) &&
           (drawing_rect || texture_level == 0);
}

/* GLES repeats over the uploaded width/height. A repeat mask smaller than
 * the decoded image defines the visible period, so compact the decoded
 * prefix per row. Clamped axes and larger masks keep the donor path. */
static inline void rgds_texture_upload_compact(uint8_t *rgba, uint32_t *width, uint32_t *height,
                                               uint8_t cms, uint8_t cmt,
                                               uint8_t masks, uint8_t maskt) {
    uint32_t mw = *width, mh = *height;
    if (!rgba || !*width || !*height) return;
    if (!(cms & G_TX_CLAMP) && masks) {
        unsigned period = 1u << (masks & 15);
        if (period < mw) mw = period;
    }
    if (!(cmt & G_TX_CLAMP) && maskt) {
        unsigned period = 1u << (maskt & 15);
        if (period < mh) mh = period;
    }
    if (mw != *width) {
        for (uint32_t y = 1; y < mh; y++)
            memmove(rgba + (size_t)y * mw * 4,
                    rgba + (size_t)y * *width * 4, (size_t)mw * 4);
    }
    *width = mw;
    *height = mh;
}
#endif
