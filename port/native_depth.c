#include <stdint.h>

extern void Port3ds_RequestDepth(void);
extern const uint32_t *Port3ds_GetDepth(int *width, int *height);

/* Count up to seven leading ones in the 18-bit RDP depth. The first
 * six exponent transitions each discard one fewer mantissa bit. */
static uint16_t encode_n64_z(uint32_t z) {
    unsigned exponent = 0;
    unsigned mask = 1u << 17;
    unsigned shift;
    while (exponent < 7 && (z & mask)) {
        ++exponent;
        mask >>= 1;
    }
    shift = exponent < 6 ? 6 - exponent : 0;
    return (uint16_t)((exponent << 13) | (((z >> shift) & 0x7ffu) << 2));
}

uint16_t PortZBuf_Read(int x, int y) {
    const uint16_t far_depth = 0xfffc;
    const uint32_t *pixels;
    uint32_t d24;
    int width, height;
    if ((unsigned)x >= 320 || (unsigned)y >= 240) return far_depth;
    Port3ds_RequestDepth();
    pixels = Port3ds_GetDepth(&width, &height);
    if (!pixels || width != 320 || height != 240) return far_depth;
    d24 = pixels[(239 - y) * 320 + x] & 0xffffffu;
    if (d24 == 0xffffffu) return far_depth;
    /* Preserve the existing one-unit bias for surface glows. */
    return encode_n64_z((uint32_t)(d24 * 0x7fc0ull / 0xffffffu + 1u) << 3);
}
