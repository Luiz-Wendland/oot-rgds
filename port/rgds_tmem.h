#ifndef RGDS_TMEM_H
#define RGDS_TMEM_H
/* Native physical texture memory. Extracted from the RGDS renderer at
 * a63964c. One instance per interpreter, no GLES or donor data types. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "native_texture_order.h"

struct RgdsTmem {
    uint64_t words[512], owner[512], serial, cutoff;
    uint64_t slot_owner[2], revision;
    uint16_t slot_base[2], slot_dxt[2];
    uint8_t slot_banks[2], valid[512];
};
struct RgdsTmemView {
    unsigned tmem, line_size_bytes, siz, lrt, ult, lrs, uls, cms, cmt, maskt;
    unsigned pitch, loaded_line, loaded_size;
};
enum { RGDS_TMEM_8=1, RGDS_TMEM_16=2, RGDS_TMEM_32=3,
       RGDS_TMEM_MIRROR=1, RGDS_TMEM_CLAMP=2 };
static inline uint8_t rgds_tmem_byte(const uint8_t *p, uintptr_t sw) {
    return *(const uint8_t *)((uintptr_t)p ^ sw);
}

/* Source fallback when the physical view cannot be proven. RGBA32 stores
 * RG and BA in separate banks, so a matching tile uses twice its line pitch.
 * LOADBLOCK and unmatched tightly packed rows remain contiguous. */
static inline uint32_t rgds_tmem_stage(uint8_t *dst, uint32_t capacity,
        const uint8_t *src, uint32_t full, const struct RgdsTmemView *v) {
    uint32_t row = v->loaded_line, size = v->loaded_size;
    uint32_t stride = v->line_size_bytes * (v->siz == RGDS_TMEM_32 ? 2u : 1u);
    if (!src || !size) return 0;
    bool matched = v->pitch && v->pitch == v->line_size_bytes && row &&
        row <= stride && full >= row && size % row == 0;
    if (!matched || (row == stride && row == full)) {
        if (!row || !full || row == full) {
            row = full = stride = size;
        } else {
            stride = v->line_size_bytes > row ? v->line_size_bytes : row;
        }
    }
    uint32_t rows = size / row;
    if (!rows || rows > capacity / stride) return 0;
    uintptr_t sw = PortRgds_TextureSwizzle(src);
    for (uint32_t y = 0; y < rows; ++y) {
        uint8_t *out = dst + y * stride;
        for (uint32_t x = 0; x < row; ++x)
            out[x] = rgds_tmem_byte(src + (size_t)y * full + x, sw);
        memset(out + row, 0, stride - row);
    }
    return rows * stride;
}

static inline bool rgds_tmem_decode_fits(uint32_t staged, unsigned line,
        unsigned siz, size_t capacity) {
    return staged && line && siz <= RGDS_TMEM_32 && staged <= capacity / (8u >> siz) &&
        (siz < RGDS_TMEM_16 || line >= 2) &&
        (siz == RGDS_TMEM_32 ? staged / 2u : staged) >= line;
}

static inline uint64_t rgds_tmem_src_word(const uint8_t *p, uintptr_t sw) {
    uint64_t word;
    if (sw == 7u && ((uintptr_t)p & 7u) == 0) {
        memcpy(&word, p, 8);
        return __builtin_bswap64(word);
    }
    if (sw == 3u && ((uintptr_t)p & 3u) == 0) {
        uint32_t a,b;
        memcpy(&a,p,4); memcpy(&b,p+4,4);
        return (uint64_t)__builtin_bswap32(a) |
               ((uint64_t)__builtin_bswap32(b) << 32);
    }
    if (!sw) {
        memcpy(&word, p, 8);
        return word;
    }
    word = 0;
    for (unsigned k = 0; k < 8; k++)
        word |= (uint64_t)rgds_tmem_byte(p+k,sw) << (8*k);
    return word;
}
/* Miyoo cmd_loadtile writes only rowBytes, swapping 4-byte halves on
 * odd rows. Merge a partial word only where previous bytes are known.
 * A word owner is the newest write to any byte, sufficient for a
 * full-word view's monotonic revision. */
static inline void rgds_tmem_write_word(struct RgdsTmem *m, uint16_t *palette, int *hash_valid,
                                  unsigned at, uint64_t word, unsigned bytes,
                                bool swap, uint64_t serial) {
    at &= 511u;
    if (bytes == 8u) {
        m->words[at] = swap ? (word << 32) | (word >> 32) : word;
        m->valid[at] = 255u;
    } else {
        uint64_t mask = (UINT64_C(1) << (bytes * 8u)) - 1u;
        unsigned valid = (1u << bytes) - 1u;
        if (swap) {
            word = (word << 32) | (word >> 32);
            mask = (mask << 32) | (mask >> 32);
            valid = ((valid << 4) | (valid >> 4)) & 255u;
        }
        if (m->owner[at] <= m->cutoff) m->valid[at] = 0;
        m->words[at] = (m->words[at] & ~mask) | (word & mask);
        m->valid[at] |= valid;
    }
    m->owner[at] = serial;
    /* Miyoo tlut_px reads the first 16-bit lane of the same physical
     * upper TMEM word. Ordinary texture loads may overwrite it. */
    if (at >= 256u && (m->valid[at] & 3u) == 3u) {
        uint16_t entry = (uint16_t)(((m->words[at] & 255u) << 8) |
                                    ((m->words[at] >> 8) & 255u));
        if (palette[at-256u] != entry) {
            palette[at-256u] = entry;
            *hash_valid = 0;
        }
    }
}
/* Standard upper-bank TLUT loads replicate each big-endian entry four
 * times in its physical word. A later non-CI view can read those bytes;
 * a later texture write updates the palette through rgds_tmem_write_word. */
static inline void rgds_tmem_load_tlut_upper(struct RgdsTmem *m, uint16_t *palette,
                                             int *hash_valid, unsigned tmem,
                                             uint32_t dest, uint32_t count) {
    if (hash_valid) *hash_valid = 0;
    if (tmem >= 256u && count <= 256u - dest) {
        uint64_t serial = ++m->serial;
        for (uint32_t k = 0; k < count; k++) {
            uint16_t c = palette[dest + k];
            uint64_t lane = (uint64_t)((c >> 8) | ((c & 255u) << 8));
            rgds_tmem_write_word(m, palette, hash_valid, 256u + dest + k,
                lane * UINT64_C(0x0001000100010001), 8u, false, serial);
        }
    } else {
        /* Nonstandard TLUT origins/wrap keep legacy handling, but never
         * trust a stale physical proof. */
        m->cutoff = ++m->serial;
    }
}

static inline void rgds_tmem_shadow_block(struct RgdsTmem *m, uint16_t *palette, int *hash_valid,
                                  unsigned slot, unsigned base, unsigned siz,
                                  unsigned uls, unsigned ult, unsigned dxt,
                                  const uint8_t *src, unsigned size) {
    uint64_t serial = ++m->serial;
    m->slot_base[slot] = base & 511u;
    m->slot_owner[slot] = 0;
    /* Do not read unsupported or out-of-range sources in the shadow.
     * Discard previous proof conservatively when the layout is unknown. */
    if (!src || uls || ult ||
        (siz != RGDS_TMEM_8 && siz != RGDS_TMEM_16 && siz != RGDS_TMEM_32) ||
        !size || size > 4096u || (siz == RGDS_TMEM_32 && (size & 3u))) {
        m->cutoff = serial;
        return;
    }
    uintptr_t sw = PortRgds_TextureSwizzle(src);
    if (siz == RGDS_TMEM_32) {
        /* Miyoo cmd_loadblock computes DXT for each pair of RGBA32
         * texels. Each pair occupies one half-word in each bank.
         * Preserve the other half and handle even an odd texel count.
         * If DXT changes inside a word, writes can alias: keep order. */
        unsigned pairs = (size + 7u)/8u;
        for (unsigned i = 0; i < pairs; i++) {
            const uint8_t *q = src + i*8u;
            unsigned bytes = size-i*8u;
            uint64_t raw;
            if (bytes >= 8u) {
                raw = rgds_tmem_src_word(q,sw);
                bytes = 8u;
            } else {
                raw = 0;
                for (unsigned k = 0; k < bytes; k++)
                    raw |= (uint64_t)rgds_tmem_byte(q+k,sw) << (8*k);
            }
            uint64_t rg = (raw & 65535u) | ((raw >> 16) & UINT64_C(0xffff0000));
            uint64_t ba = ((raw >> 16) & 65535u) | ((raw >> 32) & UINT64_C(0xffff0000));
            bool high = ((i & 1u) ^ ((i*dxt)>>11 & 1u)) != 0;
            rgds_tmem_write_word(m, palette, hash_valid, base+i/2u, rg, bytes/2u, high, serial);
            rgds_tmem_write_word(m, palette, hash_valid, base+i/2u+256u, ba, bytes/2u, high, serial);
        }
    } else {
        unsigned i = 0;
        for (; i < size/8u; i++) {
            uint64_t word = rgds_tmem_src_word(src+i*8u,sw);
            rgds_tmem_write_word(m, palette, hash_valid, base+i, word, 8u, ((i*dxt)>>11)&1u, serial);
        }
        if (size & 7u) {
            /* Miyoo zero-fills the final physical LOADBLOCK word.
             * Read only the defined tail, never the rounded-up RAM span. */
            uint64_t word = 0;
            for (unsigned k = 0; k < (size & 7u); k++)
                word |= (uint64_t)rgds_tmem_byte(src+i*8u+k,sw) << (8*k);
            rgds_tmem_write_word(m, palette, hash_valid, base+i, word, 8u, ((i*dxt)>>11)&1u, serial);
        }
    }
    m->slot_owner[slot] = serial;
    m->slot_banks[slot] = siz == RGDS_TMEM_32 ? 2u : 1u;
    m->slot_dxt[slot] = dxt;
}
static inline void rgds_tmem_shadow_tile(struct RgdsTmem *m, uint16_t *palette, int *hash_valid,
                                  unsigned slot, unsigned base, unsigned siz,
                                  const uint8_t *src, unsigned pitch,
                                  unsigned row, unsigned full, unsigned rows,
                                  bool valid_layout) {
    uint64_t serial = ++m->serial;
    m->slot_base[slot] = base & 511u;
    m->slot_owner[slot] = 0;
    unsigned banks = siz == RGDS_TMEM_32 ? 2u : 1u;
    /* Match the already bounded source-view representation. No speculative
     * reads of a trailing word, malformed rectangle, or direct 4b layout. */
    if (!valid_layout || !src ||
        (siz != RGDS_TMEM_8 && siz != RGDS_TMEM_16 && siz != RGDS_TMEM_32) ||
        !pitch || (pitch & 7u) || !row || !rows ||
        row > pitch*banks || full < row || rows > 4096u/(pitch*banks)) {
        m->cutoff = serial;
        return;
    }
    uintptr_t sw = PortRgds_TextureSwizzle(src);
    for (unsigned y = 0; y < rows; y++) {
        const uint8_t *r = src + (size_t)y * full;
        unsigned at = base + y * (pitch/8u);
        if (banks == 1u) {
            unsigned x = 0;
            for (; x+8u <= row; x += 8u)
                rgds_tmem_write_word(m, palette, hash_valid, at+x/8u, rgds_tmem_src_word(r+x,sw),
                                    8u, y&1u, serial);
            if (x < row) {
                uint64_t word = 0;
                for (unsigned k = 0; k < row-x; k++)
                    word |= (uint64_t)rgds_tmem_byte(r+x+k,sw) << (8*k);
                rgds_tmem_write_word(m, palette, hash_valid, at+x/8u, word, row-x, y&1u, serial);
            }
        } else {
            /* Miyoo cmd_loadtile: RG in the addressed bank, BA at +0x800,
             * with the same odd-row XOR4 and 4 KiB address wrap. */
            for (unsigned x = 0; x < row/4u; x += 4u) {
                unsigned n = row/4u-x;
                if (n > 4u) n = 4u;
                uint64_t rg = 0, ba = 0;
                for (unsigned k = 0; k < n; k++) {
                    const uint8_t *q = r + 4u*(x+k);
                    rg |= (uint64_t)rgds_tmem_byte(q,sw) << (16*k);
                    rg |= (uint64_t)rgds_tmem_byte(q+1,sw) << (16*k+8);
                    ba |= (uint64_t)rgds_tmem_byte(q+2,sw) << (16*k);
                    ba |= (uint64_t)rgds_tmem_byte(q+3,sw) << (16*k+8);
                }
                rgds_tmem_write_word(m, palette, hash_valid, at+x/4u, rg, n*2u, y&1u, serial);
                rgds_tmem_write_word(m, palette, hash_valid, at+x/4u+256u, ba, n*2u, y&1u, serial);
            }
        }
    }
    m->slot_owner[slot] = serial;
    m->slot_banks[slot] = banks;
    m->slot_dxt[slot] = 0;
}
struct RgdsTmemImportPlan {
    unsigned base, line, rows, banks, stride;
};
static inline uint32_t rgds_tmem_shadow_plan(struct RgdsTmem *m, const struct RgdsTmemView *view,
                                  unsigned slot, struct RgdsTmemImportPlan *plan) {
    unsigned base = view->tmem & 511u;
    unsigned line = view->line_size_bytes;
    m->revision = 0;
    unsigned banks = view->siz == RGDS_TMEM_32 ? 2u : 1u;
    if (!line ||
        view->lrt < view->ult || view->lrs < view->uls ||
        ((view->cms & (RGDS_TMEM_MIRROR|RGDS_TMEM_CLAMP)) == (RGDS_TMEM_MIRROR|RGDS_TMEM_CLAMP)) ||
        ((view->cmt & (RGDS_TMEM_MIRROR|RGDS_TMEM_CLAMP)) == (RGDS_TMEM_MIRROR|RGDS_TMEM_CLAMP)))
        return 0;
    unsigned rows = (view->lrt - view->ult) / 4u + 1u;
    if (!(view->cmt & RGDS_TMEM_CLAMP) && view->maskt &&
        rows > (1u << view->maskt)) rows = 1u << view->maskt;
    if (!rows || line > 4096u / (rows*banks) || (line & 7u)) return 0;
    unsigned n = line * rows / 8u, stride = line / 8u;
    /* Same owner/base is not sufficient: a render tile may change
     * the bank interpretation, or its row pitch may disagree with
     * the LOADBLOCK DXT accumulator. The source view is valid only
     * when its logical byte order equals the sampled physical view. */
    bool composite = base != m->slot_base[slot] ||
                     banks != m->slot_banks[slot];
    unsigned load_pitch = view->pitch;
    if (load_pitch) {
        unsigned width = (view->lrs - view->uls)/4u+1u;
        unsigned visible_bytes = (width*(4u << view->siz)+7u)/8u;
        if (line != load_pitch || visible_bytes > view->loaded_line)
            composite = true;
    } else if (n*8u*banks > view->loaded_size) {
        /* A partial LOADBLOCK can expose retained bank halves or the
         * reference's zero-filled final non-32b word. */
        composite = true;
    }
    unsigned dxt = m->slot_dxt[slot];
    /* Exact power-of-two row DXT and unswapped single rows need no
     * extra per-word phase checks. Other layouts are verified below. */
    bool check_dxt = !load_pitch && !composite &&
        dxt * stride * banks != 2048u && !(rows == 1u && dxt == 0);
    uint64_t revision = 0;
    for (unsigned b = 0; b < banks; b++)
        for (unsigned i = 0; i < n; i++) {
            unsigned at = (base+i+256u*b)&511u;
            uint64_t owner = m->owner[at];
            if (owner <= m->cutoff || m->valid[at] != 255u) return 0;
            if (owner != m->slot_owner[slot]) composite = true;
            if (!b && check_dxt && !composite) {
                unsigned row_phase = (i / stride) & 1u;
                unsigned first = i * banks;
                if ((((first*dxt)>>11)&1u) != row_phase ||
                    (banks == 2u && ((((first+1u)*dxt)>>11)&1u) != row_phase))
                    composite = true;
            }
            if (owner > revision) revision = owner;
        }
    if (!composite) return 0;
    *plan = (struct RgdsTmemImportPlan){base,line,rows,banks,stride};
    m->revision = revision;
    return n*8u*banks;
}
static inline void rgds_tmem_shadow_gather(const struct RgdsTmem *m, uint8_t *stage,
                                  const struct RgdsTmemImportPlan *plan) {
    unsigned base=plan->base, line=plan->line, rows=plan->rows;
    unsigned banks=plan->banks, stride=plan->stride;
    /* Read physical words in render-tile order. For RGBA32 reassemble
     * the two banks into the existing interleaved RGBA staging format. */
    for (unsigned y = 0; y < rows; y++)
        for (unsigned x = 0; x < stride; x++) {
            unsigned at = (base+y*stride+x)&511u;
            uint64_t word = m->words[at];
            if (y & 1u) word = (word << 32) | (word >> 32);
            if (banks == 1u) {
                memcpy(stage + y*line + x*8u, &word, 8);
            } else {
                uint64_t ba = m->words[(at+256u)&511u];
                if (y & 1u) ba = (ba << 32) | (ba >> 32);
                uint8_t *dst = stage + y*line*2u + x*16u;
                for (unsigned k = 0; k < 4; k++) {
                    uint32_t rgba = (uint32_t)((word>>(16*k))&65535u) |
                                    ((uint32_t)((ba>>(16*k))&65535u)<<16);
                    memcpy(dst+4*k, &rgba, 4);
                }
            }
        }
}
/* Resolve the cache identity once. A composite tile references the TMEM
 * snapshot; a direct load must keep the original RAM stride for DMA eviction.
 * No TMEM writes may occur between lookup and materialization. */
struct RgdsTmemImport {
    struct RgdsTmemImportPlan plan;
    const uint8_t *key;
    uint32_t bytes, row, stride, shadow;
};

static inline struct RgdsTmemImport rgds_tmem_import(struct RgdsTmem *m,
        const struct RgdsTmemView *v, unsigned slot, const uint8_t *ram,
        uint32_t full, const uint8_t keys[512]) {
    struct RgdsTmemImport item = {0};
    item.shadow = rgds_tmem_shadow_plan(m, v, slot, &item.plan);
    if (item.shadow) {
        item.key = keys + (v->tmem & 511u);
        item.bytes = item.shadow;
        item.row = item.stride = v->line_size_bytes;
    } else {
        item.key = ram;
        item.bytes = v->loaded_size;
        item.row = v->loaded_line;
        item.stride = full;
    }
    return item;
}

static inline uint32_t rgds_tmem_materialize(const struct RgdsTmem *m,
        const struct RgdsTmemView *v, const struct RgdsTmemImport *item,
        uint8_t *stage, uint32_t capacity, bool deferred) {
    if (!v->line_size_bytes) return 0;
    if (!item->shadow)
        return rgds_tmem_stage(stage, capacity, item->key, item->stride, v);
    if (item->shadow > capacity) return 0;
    if (deferred) rgds_tmem_shadow_gather(m, stage, &item->plan);
    return item->shadow;
}
#endif
