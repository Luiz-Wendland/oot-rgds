#include "rgds_texture_key.h"

extern void exit(int) __attribute__((noreturn));

static int check_extent(void) {
    if (rgds_texture_extent(0x40, 0, 0) != 0x40) return 1;
    if (rgds_texture_extent(0x40, 0x20, 0x20) != 0x40) return 2;
    if (rgds_texture_extent(0x81, 0x20, 0x40) != 0xe0) return 3; /* 5 rows, last partial */
    if (rgds_texture_extent(0x20, 0x20, 0x40) != 0x20) return 4;  /* one row */
    if (rgds_texture_extent(0x10, 0x20, 0x40) != 0x10) return 5;  /* short tail */
    if (rgds_texture_extent(0x40, 0x20, 0) != 0x40) return 6;
    return 0;
}

static int check_range(void) {
    if (rgds_texture_range_hit(0, 0x40, 0, 0, 0, UINTPTR_MAX)) return 1;
    if (rgds_texture_range_hit(1, 0x40, 0, 0, 0, UINTPTR_MAX)) return 2;
    if (!rgds_texture_range_hit(0x1000, 0x80, 0x20, 0x40, 0x10df, 0x1100)) return 3;
    if (rgds_texture_range_hit(0x1000, 0x80, 0x20, 0x40, 0x10e0, 0x1100)) return 4; /* past last row */
    if (rgds_texture_range_hit(0x1000, 0x80, 0, 0, 0x1080, 0x2000)) return 5;       /* exclusive */
    if (!rgds_texture_range_hit(UINTPTR_MAX - 4, 0x40, 0, 0, UINTPTR_MAX - 10, UINTPTR_MAX)) return 6;
    return 0;
}

static int check_key(void) {
    uint32_t m;
    m = rgds_texture_mirror_key(G_TX_WRAP, G_TX_CLAMP, 0, 0, 0x400, 0x800);
    if (m != 0) return 1;
    m = rgds_texture_mirror_key(G_TX_MIRROR | G_TX_CLAMP, G_TX_WRAP,
                                0x10, 0x20, 0x110, 0x520);
    if (m != (1u | ((0x100u & 0xfff) << 2))) return 2;
    m = rgds_texture_mirror_key(G_TX_WRAP, G_TX_MIRROR | G_TX_CLAMP,
                                0x40, 0x20, 0x10, 0x1020);
    if (m != (2u | ((0x1000u & 0xfff) << 14))) return 3;
    m = rgds_texture_mirror_key(G_TX_MIRROR | G_TX_CLAMP, G_TX_MIRROR | G_TX_CLAMP,
                                0x2000, 0x2000, 0, 0);
    if (m != 3u) return 4; /* reversed span is zero */
    m = rgds_texture_mirror_key(G_TX_MIRROR | G_TX_CLAMP, G_TX_MIRROR | G_TX_CLAMP,
                                0, 0, 0x7fff, 0x7fff);
    if (m != (3u | (0xfffu << 2) | (0xfffu << 14))) return 5;

    if (rgds_texture_wrap_masks(G_TX_WRAP, G_TX_WRAP, 5, 9) != (5 | (9 << 4))) return 6;
    if (rgds_texture_wrap_masks(G_TX_CLAMP, G_TX_MIRROR, 5, 9) != (9 << 4)) return 7;
    if (rgds_texture_wrap_masks(G_TX_MIRROR, G_TX_CLAMP, 0xff, 0xff) != 0xf) return 8;

    if (rgds_texture_load_pitch(0, 0x20, 0x40) != 0x20) return 9;
    if (rgds_texture_load_pitch(0x100, 0x20, 0x40) != 0x40) return 10;
    return 0;
}

static int check_palette(void) {
    if (!rgds_texture_tlut_ia16(G_IM_FMT_CI, G_TT_IA16)) return 1;
    if (rgds_texture_tlut_ia16(G_IM_FMT_CI, G_TT_RGBA16)) return 2;
    if (rgds_texture_tlut_ia16(G_IM_FMT_RGBA, G_TT_IA16)) return 3;
    if (rgds_texture_palette_count(G_IM_FMT_CI, G_IM_SIZ_4b) != 16) return 4;
    if (rgds_texture_palette_count(G_IM_FMT_CI, G_IM_SIZ_8b) != 256) return 5;
    if (rgds_texture_palette_count(G_IM_FMT_RGBA, G_IM_SIZ_4b) != 0) return 6;
    if (rgds_texture_palette_offset(G_IM_FMT_CI, G_IM_SIZ_4b, 0x1f) != 0xf0) return 7;
    if (rgds_texture_palette_offset(G_IM_FMT_CI, G_IM_SIZ_8b, 3) != 0) return 8;
    if (rgds_texture_palette_offset(G_IM_FMT_RGBA, G_IM_SIZ_4b, 3) != 0) return 9;
    return 0;
}

static int check_decode(void) {
    uint8_t c[4];
    rgds_texture_decode_ci(c, true, 0x12AB);
    if (c[0] != 0x12 || c[1] != 0x12 || c[2] != 0x12 || c[3] != 0xAB) return 1;
    rgds_texture_decode_ci(c, false, 0xFFFF);
    if (c[0] != 0xFF || c[1] != 0xFF || c[2] != 0xFF || c[3] != 255) return 2;
    rgds_texture_decode_ci(c, false, 0x0000);
    if (c[0] != 0 || c[1] != 0 || c[2] != 0 || c[3] != 0) return 3;
    rgds_texture_decode_ci(c, false, 0x8010);
    if (c[0] != 0x84 || c[1] != 0x00 || c[2] != 0x42 || c[3] != 0) return 4;
    rgds_texture_decode_ci(c, false, 0x001F);
    if (c[0] != 0x00 || c[1] != 0x00 || c[2] != 0x7B || c[3] != 255) return 5;
    /* FID-05: exhaustive 32 levels per RGB component and both alpha bits,
     * plus every 8-bit IA16 pair, using bit replication (internal oracle;
     * external pin/licence decision remains open). */
    for (uint32_t v = 0; v < 0x10000u; v++) {
        unsigned r = v >> 11, g = (v >> 6) & 31u, b = (v >> 1) & 31u, a = v & 1u;
        rgds_texture_decode_ci(c, false, (uint16_t)v);
        if (c[0] != ((r << 3) | (r >> 2)) || c[1] != ((g << 3) | (g >> 2)) ||
            c[2] != ((b << 3) | (b >> 2)) || c[3] != (a ? 255u : 0u)) return 6;
        rgds_texture_decode_ci(c, true, (uint16_t)v);
        if (c[0] != (v >> 8) || c[1] != (v >> 8) || c[2] != (v >> 8) ||
            c[3] != (v & 0xffu)) return 7;
    }
    return 0;
}

static int check_rect_and_lod(void) {
    if (!rgds_texture_rect_one_to_one(true, 0, 0, 0, 0)) return 1;
    if (rgds_texture_rect_one_to_one(false, 0, 0, 0, 0)) return 2;
    if (rgds_texture_rect_one_to_one(true, 0x21, 0, 0, 0)) return 3;
    if (rgds_texture_rect_one_to_one(true, 0, 0x21, 0, 0)) return 4;
    if (rgds_texture_rect_one_to_one(true, 0, 0, 1, 0)) return 5;
    if (rgds_texture_rect_one_to_one(true, 0, 0, 0, 1)) return 6;
    if (rgds_texture_rect_one_to_one(true, 0, 0x1F, 0, 0)) return 7;
    if (!rgds_texture_rect_one_to_one(true, 0, 0x20, 0, 0)) return 8;

    if (!rgds_texture_lod_force_max(0, false, 0)) return 8;
    if (!rgds_texture_lod_force_max(0, true, 1)) return 9;
    if (rgds_texture_lod_force_max(0, false, 1)) return 10;
    if (rgds_texture_lod_force_max(1u << G_MDSFT_TEXTLOD, false, 0)) return 11;
    if (rgds_texture_lod_force_max(1u << G_MDSFT_TEXTDETAIL, true, 0)) return 12;
    if (rgds_texture_lod_force_max(3u << G_MDSFT_TEXTDETAIL, false, 0)) return 13;
    return 0;
}

static int check_compact(void) {
    uint8_t img[4 * 4 * 4];
    uint32_t w, h;
    for (unsigned y = 0; y < 4; y++)
        for (unsigned x = 0; x < 4; x++)
            for (unsigned c = 0; c < 4; c++)
                img[(y * 4 + x) * 4 + c] = (uint8_t)(y * 16 + x * 4 + c);

    w = 4; h = 4;
    rgds_texture_upload_compact(img, &w, &h, G_TX_WRAP, G_TX_WRAP, 1, 0);
    if (w != 2 || h != 4) return 1;
    if (img[0] != 0 || img[4] != 4 || img[8] != 16 || img[12] != 20 || img[16] != 32) return 2;
    if (img[(3 * 2 + 1) * 4 + 3] != 3 * 16 + 1 * 4 + 3) return 3;

    w = 4; h = 4;
    rgds_texture_upload_compact(img, &w, &h, G_TX_WRAP, G_TX_WRAP, 5, 5);
    if (w != 4 || h != 4) return 4; /* period >= dimension: unchanged */

    w = 4; h = 4;
    rgds_texture_upload_compact(img, &w, &h, G_TX_CLAMP, G_TX_CLAMP, 1, 1);
    if (w != 4 || h != 4) return 5;

    w = 0; h = 4;
    rgds_texture_upload_compact(img, &w, &h, G_TX_WRAP, G_TX_WRAP, 1, 1);
    if (w != 0 || h != 4) return 6;
    rgds_texture_upload_compact(NULL, &w, &h, G_TX_WRAP, G_TX_WRAP, 1, 1);
    if (w != 0 || h != 4) return 7;
    return 0;
}

int main(void) {
    int rc;
    if ((rc = check_extent())) return 10 + rc;
    if ((rc = check_range())) return 20 + rc;
    if ((rc = check_key())) return 30 + rc;
    if ((rc = check_palette())) return 40 + rc;
    if ((rc = check_decode())) return 50 + rc;
    if ((rc = check_rect_and_lod())) return 60 + rc;
    if ((rc = check_compact())) return 70 + rc;
    return 0;
}
