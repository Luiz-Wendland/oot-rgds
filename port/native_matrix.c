#include "ultra64.h"

/* N64 matrices store pairs of signed 16.16 values in two planes. Operate
 * on unsigned words so packing a negative component never shifts a sign. */
void guMtxF2L(f32 src[4][4], Mtx *out) {
    unsigned row, col;
    for (row = 0; row < 4; ++row) {
        for (col = 0; col < 4; col += 2) {
            unsigned plane = row / 2;
            unsigned word = (row % 2) * 2 + col / 2;
            u32 left = (u32)FTOFIX32(src[row][col]);
            u32 right = (u32)FTOFIX32(src[row][col + 1]);
            out->m[plane][word] = (s32)((left & 0xffff0000u) | (right >> 16));
            out->m[plane + 2][word] = (s32)((left << 16) | (right & 0xffffu));
        }
    }
}

void guMtxL2F(f32 out[4][4], Mtx *src) {
    unsigned row, col;
    for (row = 0; row < 4; ++row) {
        for (col = 0; col < 4; ++col) {
            unsigned word = (row % 2) * 2 + col / 2;
            unsigned shift = (col % 2) ? 0 : 16;
            u32 hi = (u32)src->m[row / 2][word] >> shift;
            u32 lo = (u32)src->m[row / 2 + 2][word] >> shift;
            s32 value = (s32)((hi << 16) | (lo & 0xffffu));
            out[row][col] = FIX32TOF(value);
        }
    }
}

void guMtxIdentF(f32 out[4][4]) {
    unsigned i, j;
    for (i = 0; i < 4; ++i)
        for (j = 0; j < 4; ++j) out[i][j] = i == j ? 1.0f : 0.0f;
}

void guMtxIdent(Mtx *out) {
    f32 identity[4][4];
    guMtxIdentF(identity);
    guMtxF2L(identity, out);
}
