/* Exhaustive FID-05 CI palette decode fixture.
 * Uses the actual production helper port/rgds_texture_key.h. The oracle is
 * the standard N64/RDP 5-bit-to-8-bit bit replication (v << 3) | (v >> 2):
 * 0 -> 0, 31 -> 255, monotone, and every 5-bit value maps to its top bits
 * replicated into the LSBs. The previous main-line floor formula
 * (v * 255) / 31 differs from this by 1 LSB for several levels. */
#include <stdint.h>
#include <stdio.h>
#include "rgds_texture_key.h"

static unsigned expand5(unsigned v) {
    return (v << 3) | (v >> 2);
}

int main(void) {
    uint8_t rgba[4];
    unsigned floor_diff = 0;

    for (unsigned v = 0; v < 32; v++) {
        if (expand5(v) != ((v * 255u) / 31u)) {
            floor_diff++;
        }
    }

    /* All 65,536 RGBA5551/IA16 palette codes: 32 levels per RGB component,
     * both alpha bits, plus all 8-bit intensity/alpha pairs. */
    for (uint32_t value = 0; value < 0x10000u; value++) {
        unsigned r = (value >> 11) & 31u;
        unsigned g = (value >> 6) & 31u;
        unsigned b = (value >> 1) & 31u;
        unsigned a = value & 1u;
        rgds_texture_decode_ci(rgba, false, (uint16_t)value);
        if (rgba[0] != expand5(r) || rgba[1] != expand5(g) || rgba[2] != expand5(b) ||
            rgba[3] != (a ? 255u : 0u)) {
            fprintf(stderr, "FAIL FID-05 RGBA16 value=0x%04x got=%u,%u,%u,%u\n",
                    (unsigned)value, rgba[0], rgba[1], rgba[2], rgba[3]);
            return 1;
        }
        rgds_texture_decode_ci(rgba, true, (uint16_t)value);
        if (rgba[0] != (value >> 8) || rgba[1] != (value >> 8) ||
            rgba[2] != (value >> 8) || rgba[3] != (value & 0xffu)) {
            fprintf(stderr, "FAIL FID-05 IA16 value=0x%04x\n", (unsigned)value);
            return 2;
        }
    }
    printf("PASS: FID-05 exhaustive CI decode 0..31/component + alpha and 65536 RGBA16/IA16 codes (floor-divergent levels=%u/32)\n",
           floor_diff);
    return 0;
}
