/* Baseline, interleaved JFIF room images. Decode one MCU at a time from
 * the guest u64 array and commit only after the whole scan succeeds. */
#include "native_texture_order.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { WIDTH = 320, HEIGHT = 240, BYTES = WIDTH * HEIGHT * 2 };
extern void gfx_texture_cache_invalidate_range(const void *, uint32_t);

typedef struct {
    unsigned first[16], count[16], offset[16];
    unsigned char value[256];
    int valid;
} Codes;

typedef struct {
    unsigned id, h, v, q, dc, ac;
    int predictor;
    float samples[32][32];
} Channel;

typedef struct {
    const unsigned char *src;
    unsigned pos, left, byte, restart, order[3], width, height;
    int error;
    Codes codes[2][4];
    unsigned quant[4][64];
    Channel ch[3];
    float basis[8][8];
} Room;

static unsigned octet(Room *r) {
    if (r->pos >= BYTES) {
        r->error = 1;
        return 0;
    }
    return r->src[r->pos++ ^ 7u];
}

static unsigned word(Room *r) {
    unsigned hi = octet(r);
    return hi * 256 + octet(r);
}

static int tables(Room *r, unsigned end, int huffman) {
    while (r->pos < end) {
        unsigned tag = octet(r), index = tag & 15, kind = tag >> 4;
        if (index > 3 || kind > 1) return 0;
        if (!huffman) {
            if (end - r->pos < 64u << kind) return 0;
            for (unsigned i = 0; i < 64; i++) {
                unsigned q = kind ? word(r) : octet(r);
                if (!q) return 0;
                r->quant[index][i] = q;
            }
        } else {
            if (end - r->pos < 16) return 0;
            Codes *c = &r->codes[kind][index];
            unsigned total = 0, next = 0;
            for (unsigned i = 0; i < 16; i++) {
                c->offset[i] = total;
                c->first[i] = next;
                c->count[i] = octet(r);
                total += c->count[i];
                next += c->count[i];
                if (next > (2u << i)) return 0;
                next *= 2;
            }
            if (!total || total > 256 || total > end - r->pos) return 0;
            for (unsigned i = 0; i < total; i++) c->value[i] = octet(r);
            c->valid = 1;
        }
    }
    return 1;
}

static int header(Room *r) {
    r->pos = 2;
    while (r->pos <= BYTES - 4) {
        if (octet(r) != 255) return 0;
        unsigned marker = octet(r), length = word(r);
        if (length < 2 || length - 2 > BYTES - r->pos) return 0;
        unsigned end = r->pos + length - 2;
        if (marker == 0xdb || marker == 0xc4) {
            if (!tables(r, end, marker == 0xc4)) return 0;
        } else if (marker == 0xdd) {
            if (length != 4) return 0;
            r->restart = word(r);
        } else if (marker == 0xc0) {
            if (r->width || length != 17 || octet(r) != 8 || word(r) != HEIGHT ||
                word(r) != WIDTH || octet(r) != 3) return 0;
            for (unsigned i = 0; i < 3; i++) {
                Channel *c = &r->ch[i];
                c->id = octet(r);
                unsigned hv = octet(r);
                c->h = hv >> 4;
                c->v = hv & 15;
                c->q = octet(r);
                if (!c->h || !c->v || c->h > 4 || c->v > 4 || c->q > 3) return 0;
                if (c->h > r->width) r->width = c->h;
                if (c->v > r->height) r->height = c->v;
            }
        } else if (marker == 0xda) {
            if (!r->width || length != 12 || octet(r) != 3) return 0;
            unsigned seen = 0;
            for (unsigned i = 0; i < 3; i++) {
                unsigned id = octet(r), pair = octet(r), j = 0;
                while (j < 3 && r->ch[j].id != id) j++;
                if (j == 3 || (seen & (1u << j)) || (pair & 0xcc)) return 0;
                seen |= 1u << j;
                r->order[i] = j;
                Channel *c = &r->ch[j];
                c->dc = pair >> 4;
                c->ac = pair & 15;
                if (!r->quant[c->q][0] || !r->codes[0][c->dc].valid ||
                    !r->codes[1][c->ac].valid) return 0;
            }
            return word(r) == 63 && octet(r) == 0;
        } else if (marker != 0xfe && (marker < 0xe0 || marker > 0xef)) return 0;
        r->pos = end;
    }
    return 0;
}

static unsigned bit(Room *r) {
    if (!r->left) {
        r->byte = octet(r);
        if (r->byte == 255 && octet(r) != 0) r->error = 1;
        r->left = 8;
    }
    return (r->byte >> --r->left) & 1;
}

static unsigned symbol(Room *r, const Codes *c) {
    unsigned prefix = 0;
    for (unsigned i = 0; i < 16; i++) {
        prefix = prefix * 2 + bit(r);
        unsigned slot = prefix - c->first[i];
        if (slot < c->count[i]) return c->value[c->offset[i] + slot];
    }
    return 256;
}

static int amplitude(Room *r, unsigned n) {
    if (!n) return 0;
    int v = 0;
    for (unsigned i = 0; i < n; i++) v = v * 2 + (int)bit(r);
    return v < (1 << (n - 1)) ? v + 1 - (1 << n) : v;
}

static int block(Room *r, Channel *c, unsigned x, unsigned y) {
    static const unsigned char order[64] = {
        0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,
        12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,
        35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,
        58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63
    };
    float data[64] = {0}, row[8][8];
    unsigned n = symbol(r, &r->codes[0][c->dc]);
    if (n > 11) return 0;
    c->predictor += amplitude(r, n);
    data[0] = (float)((int64_t)c->predictor * r->quant[c->q][0]);
    for (unsigned k = 1; k < 64;) {
        unsigned token = symbol(r, &r->codes[1][c->ac]);
        if (!token) break;
        if (token == 0xf0) {
            k += 16;
            if (k > 64) return 0;
            continue;
        }
        k += token >> 4;
        n = token & 15;
        if (k >= 64 || !n || n > 10) return 0;
        data[order[k]] = (float)(amplitude(r, n) * (int)r->quant[c->q][k]);
        k++;
    }
    if (r->error) return 0;
    /* Preserve single-precision accumulation order before RGB555 truncation. */
    for (unsigned pass = 0; pass < 2; pass++)
        for (unsigned j = 0; j < 8; j++)
            for (unsigned i = 0; i < 8; i++) {
                float sum = 0;
                for (unsigned k = 0; k < 8; k++)
                    sum += pass ? row[k][i] * r->basis[k][j] : data[j*8+k] * r->basis[k][i];
                if (pass) c->samples[y+j][x+i] = sum + (c == r->ch ? 128.f : 0.f);
                else row[j][i] = sum;
            }
    return 1;
}

static unsigned five(float v) {
    return v <= 0 ? 0 : v >= 255 ? 31 : (unsigned)v >> 3;
}

static int scan(Room *r, unsigned char *out) {
    for (unsigned k = 0; k < 8; k++)
        for (unsigned x = 0; x < 8; x++)
            r->basis[k][x] = (float)((k ? 1.0 : 1.0/sqrt(2.0)) *
                cos((2*x+1)*k*3.14159265358979323846/16) / 2);
    unsigned mcu = 0, rst = 0;
    for (unsigned y = 0; y < HEIGHT; y += 8*r->height)
        for (unsigned x = 0; x < WIDTH; x += 8*r->width, mcu++) {
            if (r->restart && mcu && !(mcu % r->restart)) {
                r->left = 0;
                if (octet(r) != 255 || octet(r) != 0xd0 + (rst++ & 7)) return 0;
                for (unsigned i = 0; i < 3; i++) r->ch[i].predictor = 0;
            }
            for (unsigned i = 0; i < 3; i++) {
                Channel *c = &r->ch[r->order[i]];
                for (unsigned v = 0; v < c->v; v++)
                    for (unsigned u = 0; u < c->h; u++)
                        if (!block(r, c, 8*u, 8*v)) return 0;
            }
            for (unsigned j = 0; j < 8*r->height && y+j < HEIGHT; j++)
                for (unsigned i = 0; i < 8*r->width && x+i < WIDTH; i++) {
                    float p[3];
                    for (unsigned k = 0; k < 3; k++) {
                        Channel *c = &r->ch[k];
                        p[k] = c->samples[j*c->v/r->height][i*c->h/r->width];
                    }
                    unsigned rgb = (five(p[0]+1.402f*p[2]) << 11) |
                        (five(p[0]-0.344136f*p[1]-0.714136f*p[2]) << 6) |
                        (five(p[0]+1.772f*p[1]) << 1) | 1;
                    unsigned at = 2*((y+j)*WIDTH+x+i);
                    out[at ^ 7] = rgb >> 8;
                    out[(at+1) ^ 7] = rgb;
                }
        }
    return !r->error;
}

int PortJpeg_DecodeRoomImageInPlace(void *data) {
    const unsigned char *p = data;
    if (!p || ((uintptr_t)p & 7) || p[7] != 255 || p[6] != 216 ||
        p[5] != 255 || p[4] != 224) return 0;
    Room *r = calloc(1, sizeof(*r));
    if (!r) return -1;
    r->src = p;
    unsigned char *out = malloc(BYTES);
    int ok = out && header(r) && scan(r, out);
    if (ok) {
        memcpy(data, out, BYTES);
        PortRgds_ForgetTextureRange(data, BYTES);
        gfx_texture_cache_invalidate_range(data, BYTES);
    }
    free(out);
    free(r);
    return ok ? 1 : -1;
}
