/* Host fixture for FID-16 (E + F) using the actual donor buffer definitions
 * (donor/src/buffers/zbuffer.c) and the actual shared bounds helper
 * (donor/include/fid16_safety.h). No ROM, GPU, emulator or game execution. */
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fid16_safety.h"

#define W 320
#define H 240

extern unsigned short gZBuffer[H][W];
extern unsigned short gPauseBgFrameBuffer[H][W];

static unsigned short saved_zbuf[H][W];
static unsigned short saved_pause[H][W];

static int fail(const char *why) {
    fprintf(stderr, "FAIL FID-16 fixture: %s\n", why);
    return 1;
}

static unsigned short pack5551(unsigned r, unsigned g, unsigned b, unsigned a) {
    return (unsigned short)(((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | (a ? 1u : 0u));
}

static int test_storage_separation(void) {
    uintptr_t z = (uintptr_t)&gZBuffer[0][0];
    uintptr_t p = (uintptr_t)&gPauseBgFrameBuffer[0][0];
    uintptr_t z_end = z + sizeof(gZBuffer);
    uintptr_t p_end = p + sizeof(gPauseBgFrameBuffer);

    if (sizeof(gZBuffer) != 153600u || sizeof(gPauseBgFrameBuffer) != 153600u) {
        return fail("both buffers must be 320x240 u16 (153600 bytes)");
    }
    if ((z & 63u) != 0u || (p & 63u) != 0u) {
        return fail("both buffers must be 64-byte aligned");
    }
    if (z == p || !(z_end <= p || p_end <= z)) {
        return fail("pause buffer aliases gZBuffer");
    }

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            gZBuffer[y][x] = (unsigned short)(0x8000u ^ ((unsigned)y * 257u + (unsigned)x * 17u));
        }
    }
    memcpy(saved_zbuf, gZBuffer, sizeof(gZBuffer));

    /* A pause/transition capture writes RGBA5551 into the pause buffer.
     * This is the same packing as rgds_gles_capture_top5551. */
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            gPauseBgFrameBuffer[y][x] = pack5551((unsigned)x * 8u / 320u, (unsigned)y * 8u / 240u,
                                                  (unsigned)(x ^ y) & 0xffu, 1u);
        }
    }
    if (memcmp(gZBuffer, saved_zbuf, sizeof(gZBuffer)) != 0) {
        return fail("writing 5551 pause capture changed gZBuffer");
    }
    if ((gPauseBgFrameBuffer[0][0] & 1u) != 1u || gPauseBgFrameBuffer[H - 1][W - 1] == 0) {
        return fail("pause buffer did not retain captured 5551 image");
    }

    /* The converse: later depth writes to gZBuffer must not alter the
     * captured image needed by PreRender_RestoreFramebuffer. */
    memcpy(saved_pause, gPauseBgFrameBuffer, sizeof(gPauseBgFrameBuffer));
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            gZBuffer[y][x] = (unsigned short)((y * W + x) & 0xffff);
        }
    }
    if (memcmp(gPauseBgFrameBuffer, saved_pause, sizeof(gPauseBgFrameBuffer)) != 0) {
        return fail("depth writes to gZBuffer changed the pause capture");
    }
    return 0;
}

static unsigned short expected_read(const unsigned short zbuf[H][W], int x, int y) {
    int cx = x < 0 ? 0 : (x >= W ? W - 1 : x);
    int cy = y < 0 ? 0 : (y >= H ? H - 1 : y);
    return zbuf[cy][cx];
}

static int test_bounds(void) {
    static unsigned short local[H][W];
    static const int bad_x[] = { INT_MIN, -2147483647, -100000, -321, -320, -1, W, W + 1, 100000, INT_MAX };
    static const int bad_y[] = { INT_MIN, -2147483647, -100000, -241, -240, -1, H, H + 1, 100000, INT_MAX };

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            local[y][x] = (unsigned short)(((unsigned)y * 641u) ^ ((unsigned)x * 131u) ^ 0x5a3cu);
        }
    }
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            if (rgds_fid16_read_zbuf(local, x, y) != local[y][x]) {
                return fail("valid coordinates changed the direct gZBuffer lookup");
            }
        }
    }
    for (size_t yi = 0; yi < sizeof(bad_y) / sizeof(bad_y[0]); yi++) {
        for (size_t xi = 0; xi < sizeof(bad_x) / sizeof(bad_x[0]); xi++) {
            int x = bad_x[xi], y = bad_y[yi];
            if (rgds_fid16_read_zbuf(local, x, y) != expected_read(local, x, y)) {
                return fail("out-of-range coordinate was not clamped to the nearest edge");
            }
        }
    }
    for (int y = -8; y <= H + 8; y++) {
        for (int x = -8; x <= W + 8; x++) {
            if (rgds_fid16_read_zbuf(local, x, y) != expected_read(local, x, y)) {
                return fail("near-boundary sweep mismatch");
            }
        }
    }

    /* Boot semantics remain depth zero at (0,0) and valid reads stay exact
     * on the real gZBuffer symbol. */
    memset(gZBuffer, 0, sizeof(gZBuffer));
    if (rgds_fid16_read_zbuf(gZBuffer, 0, 0) != 0) {
        return fail("zeroed boot gZBuffer must read as zero");
    }
    gZBuffer[0][0] = 0x1234;
    gZBuffer[H - 1][W - 1] = 0xabcd;
    if (rgds_fid16_read_zbuf(gZBuffer, -500, -500) != 0x1234 ||
        rgds_fid16_read_zbuf(gZBuffer, 500, 500) != 0xabcd) {
        return fail("real gZBuffer edge clamp mismatch");
    }
    return 0;
}

int main(void) {
    if (test_storage_separation()) return 1;
    if (test_bounds()) return 2;
    puts("PASS: FID-16 host fixture: 153600-byte pause buffer separated from gZBuffer, 5551 capture leaves depth intact, bounds clamp without changing valid coordinates");
    return 0;
}
