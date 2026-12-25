#define _POSIX_C_SOURCE 200809L
/* Deterministic property/fuzz harness for Phase III.
 * Reads generated vector lines from a file (or stdin), exercises the real
 * material/shader/key/alpha/texture/clip/replay-record code, checks
 * invariants and prints one machine-readable result line per input. */
#include "rgds_shader_source.h"
#include "rgds_material.h"
#include "rgds_material_key_lab.h"
#include "rgds_alpha_pass_lab.h"
#include "rgds_texture_key.h"
#include "rgds_clip.h"
#include "rgds_replay_record.h"
#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t fnv_init(void) { return UINT64_C(1469598103934665603); }
static void fnv_bytes(uint64_t *h, const void *p, size_t n) {
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) { *h ^= b[i]; *h *= UINT64_C(1099511628211); }
}
static void fnv_u32(uint64_t *h, uint32_t v) { fnv_bytes(h, &v, 4); }
static void fnv_u64(uint64_t *h, uint64_t v) { fnv_bytes(h, &v, 8); }

static uint32_t bits_f32(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static float f32_bits(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }

struct Tok { char *p; };
static int next_tok(char **save, char **out) {
    char *t = strtok_r(NULL, " \t\r\n", save);
    if (!t) return 0;
    *out = t; return 1;
}
static uint64_t tok_u64(char **save) { char *t; assert(next_tok(save, &t)); return strtoull(t, NULL, 0); }
static uint32_t tok_u32(char **save) { return (uint32_t)tok_u64(save); }
static int tok_i(char **save) {
    char *t; assert(next_tok(save, &t));
    return (int)strtol(t, NULL, 0);
}

/* ---------- mock record GL ---------- */
static unsigned m_vao_gen, m_vbo_gen, m_vao_bind, m_buffer_bind, m_attrib_enable;
static unsigned m_attrib_ptr, m_uploads, m_del_vao, m_del_vbo;
static size_t m_upload_bytes;
static const void *m_uploaded;
static uint64_t m_gl_hash;
static void mg_log(uint32_t code, uint32_t a, uint32_t b) {
    fnv_u32(&m_gl_hash, code); fnv_u32(&m_gl_hash, a); fnv_u32(&m_gl_hash, b);
}
static void mg_gen_vao(GLsizei n, GLuint *p) { assert(n == 1); *p = 11; m_vao_gen++; mg_log(1, *p, 0); }
static void mg_gen_vbo(GLsizei n, GLuint *p) { assert(n == 1); *p = 12; m_vbo_gen++; mg_log(2, *p, 0); }
static void mg_bind_vao(GLuint id) { m_vao_bind++; mg_log(3, id, 0); }
static void mg_bind_vbo(GLenum t, GLuint id) { assert(t == GL_ARRAY_BUFFER); m_buffer_bind++; mg_log(4, id, t); }
static void mg_enable(GLuint i) { m_attrib_enable++; mg_log(5, i, 0); }
static void mg_attrib(GLuint i, GLint n, GLenum t, GLboolean norm, GLsizei stride, const void *off) {
    assert(n == 4 && t == GL_FLOAT && !norm && stride == 80 && i == m_attrib_ptr % 5 && (uintptr_t)off == i * 16u);
    m_attrib_ptr++; mg_log(6, i, (uint32_t)(uintptr_t)off);
}
static void mg_buffer(GLenum target, GLsizeiptr bytes, const void *p, GLenum usage) {
    assert(target == GL_ARRAY_BUFFER && usage == GL_STREAM_DRAW && p && bytes > 0);
    m_uploaded = p; m_upload_bytes = (size_t)bytes; m_uploads++;
    mg_log(7, (uint32_t)bytes, usage);
    fnv_bytes(&m_gl_hash, p, (size_t)bytes);
}
static void mg_del_vao(GLsizei n, const GLuint *p) { assert(n == 1 && *p == 11); m_del_vao++; mg_log(8, *p, 0); }
static void mg_del_vbo(GLsizei n, const GLuint *p) { assert(n == 1 && *p == 12); m_del_vbo++; mg_log(9, *p, 0); }
static int mg_fail(const char *m, ...) { assert(m); return 0; }

static const struct rgds_gl_dispatch mock_gl = {
    .GenVertexArrays = mg_gen_vao, .GenBuffers = mg_gen_vbo,
    .BindVertexArray = mg_bind_vao, .BindBuffer = mg_bind_vbo,
    .EnableVertexAttribArray = mg_enable, .VertexAttribPointer = mg_attrib,
    .BufferData = mg_buffer, .DeleteVertexArrays = mg_del_vao, .DeleteBuffers = mg_del_vbo
};

#define MAX_PROGS 8
static struct ShaderProgram progs[MAX_PROGS];
static unsigned prog_defined[MAX_PROGS];

static void reset_prog(unsigned i, uint64_t key, uint32_t flags, uint8_t ref) {
    assert(i < MAX_PROGS);
    memset(&progs[i], 0, sizeof progs[i]);
    progs[i] = (struct ShaderProgram){ .key = key, .flags = flags, .id = 20 + i,
        .prim = 4, .env = 5, .fog = 6, .lod = 7, .plod = 8, .pose = 1, .dither = 2,
        .dither_width = 3, .filter0 = 10, .filter1 = 11, .blend = 12,
        .alpha_ref = 9, .blend_weight = 13, .decal_slope = -1, .sampler_loc = {0, 1} };
    (void)ref;
}

static void handle_shader(char **save) {
    uint64_t key = tok_u64(save); uint32_t flags = tok_u32(save);
    uint64_t norm = rgds_material_source_key(key, flags);
    assert(rgds_material_source_key(norm, flags) == norm);
    assert(!((key ^ norm) & UINT64_C(0xf000f000f000f000)));
    if (!RGDS_P2_CC9_SPECIALIZE || !(flags & RGDS_SHADER_OPT_CC9)) assert(norm == key);
    char a[8192], b[8192], tiny[8];
    memset(tiny, 0xa5, sizeof tiny);
    assert(rgds_shader_fragment_source(a, sizeof a, key, flags));
    assert(rgds_shader_fragment_source(b, sizeof b, norm, flags));
    assert(strcmp(a, b) == 0);
    char c[8192];
    assert(rgds_shader_fragment_source(c, sizeof c, key, flags));
    assert(strcmp(a, c) == 0);
    unsigned late = rgds_shader_late_tex_mask(key, flags);
    assert(rgds_shader_late_tex_mask(norm, flags) == late);
    assert((late & ~3u) == 0);
    if (!(flags & RGDS_SHADER_OPT_CC9) || !(flags & RGDS_SHADER_OPT_ALPHA_CYCLE0) ||
        !(flags & RGDS_SHADER_OPT_ALPHA_THRESHOLD) ||
        !(flags & (SHADER_OPT_TEX0 | SHADER_OPT_TEX1))) assert(late == 0);
    /* Small buffer must fail closed and never write past its capacity. */
    memset(tiny, 0xa5, sizeof tiny);
    assert(!rgds_shader_fragment_source(tiny, 1, key, flags));
    for (unsigned i = 1; i < sizeof tiny; i++) assert(tiny[i] == (char)0xa5);
    uint64_t h = fnv_init();
    fnv_bytes(&h, a, strlen(a)); fnv_u32(&h, flags); fnv_u64(&h, norm); fnv_u32(&h, late);
    printf("SH %016" PRIx64 " %08" PRIx32 " %016" PRIx64 " %u %016" PRIx64 "\n",
           key, flags, norm, late, h);
}

static uint32_t known_flag_mask(void) {
    return SHADER_OPT_ALPHA | SHADER_OPT_TEXTURE_EDGE | RGDS_SHADER_OPT_KEEP_COLOR |
        RGDS_SHADER_OPT_FOG_PRIM | RGDS_SHADER_OPT_RGB555 | RGDS_SHADER_OPT_CC8_REFERENCE |
        RGDS_SHADER_OPT_FOG_RDP5 | RGDS_SHADER_OPT_COPY_ALPHA | RGDS_SHADER_OPT_SHADE_PATTERN |
        RGDS_SHADER_OPT_DECAL_COMPARE | RGDS_SHADER_OPT_ALPHA_THRESHOLD |
        RGDS_SHADER_OPT_COVERAGE32 | RGDS_SHADER_OPT_ALPHA_DITHER | RGDS_SHADER_OPT_ALPHA_CVG_ONE |
        RGDS_SHADER_OPT_BLEND_FOG_ALPHA | RGDS_SHADER_OPT_BLEND_FOG_ADD |
        RGDS_SHADER_OPT_BLEND_SHADE_ALPHA | RGDS_SHADER_OPT_BLEND_FOG_WEIGHT |
        RGDS_SHADER_OPT_BLEND_RDP5 | RGDS_SHADER_OPT_MID_TEXEL | RGDS_SHADER_OPT_AFFINE_UV |
        RGDS_SHADER_OPT_ALPHA_CYCLE0 | RGDS_SHADER_OPT_CC9 | SHADER_OPT_FOG |
        RGDS_SHADER_OPT_ALPHA_PATTERN | RGDS_SHADER_OPT_ALPHA_INVERT |
        RGDS_SHADER_OPT_ALPHA_BAYER | RGDS_SHADER_OPT_DEPTH_ONLY |
        RGDS_SHADER_OPT_PROBE_FLAT_RGB | RGDS_SHADER_OPT_PROBE_DEC_UNCHECKED |
        SHADER_OPT_TEX0 | SHADER_OPT_TEX1;
}
static void handle_plan(char **save) {
    uint32_t high = tok_u32(save), low = tok_u32(save), usage = tok_u32(save);
    int two = tok_i(save), blend = tok_i(save), fog = tok_i(save), edge = tok_i(save);
    int thresh = tok_i(save), zupd = tok_i(save), rgba16 = tok_i(save);
    struct RgdsBlendCache cache = {0};
    struct RgdsMaterial m1 = rgds_material_plan(&cache, high, low, two, blend, fog, edge, thresh, zupd, rgba16);
    struct RgdsMaterial m2 = rgds_material_plan(&cache, high, low, two, blend, fog, edge, thresh, zupd, rgba16);
    assert(m1.flags == m2.flags && m1.blend == m2.blend && m1.fog == m2.fog &&
           m1.use_alpha == m2.use_alpha && m1.test_first_alpha == m2.test_first_alpha);
    assert((m1.flags & ~known_flag_mask()) == 0);
    assert(m1.use_alpha == ((m1.flags & SHADER_OPT_ALPHA) != 0));
    assert(m1.fog == ((m1.flags & SHADER_OPT_FOG) != 0));
    int cycle = (int)(high & (3u << G_MDSFT_CYCLETYPE));
    int color_cycle = cycle == G_CYC_1CYCLE || cycle == G_CYC_2CYCLE;
    assert(((m1.flags & RGDS_SHADER_OPT_CC9) != 0) == color_cycle);
    const uint32_t keep_color_blender =
        GBL_c1((uint32_t)G_BL_CLR_BL, G_BL_0, G_BL_CLR_MEM, G_BL_1MA) |
        GBL_c2((uint32_t)G_BL_CLR_BL, G_BL_0, G_BL_CLR_MEM, G_BL_1MA);
    if (!two && zupd && thresh && (low & G_ZS_PRIM) && (low & FORCE_BL) &&
        (low & 0xffff0000u) == keep_color_blender)
        assert(m1.flags & RGDS_SHADER_OPT_KEEP_COLOR);
    if (m1.test_first_alpha) assert(m1.flags & RGDS_SHADER_OPT_ALPHA_CYCLE0);
    uint32_t f = rgds_material_flags(m1, usage, high, low, rgba16);
    assert((f & ~known_flag_mask()) == 0);
    assert((f & m1.flags) == m1.flags);
    assert(((f & (SHADER_OPT_TEX0 | SHADER_OPT_TEX1)) & ~(usage & (SHADER_OPT_TEX0 | SHADER_OPT_TEX1))) == 0);
    uint32_t f2 = rgds_material_flags(m1, usage, high, low, rgba16);
    assert(f == f2);
    printf("PLAN %08" PRIx32 " %08" PRIx32 " %u %u %u %u %u\n",
           m1.flags, f, m1.blend, m1.fog, m1.use_alpha, m1.test_first_alpha, cycle);
}

static void handle_alpha(char **save) {
    uint64_t key = tok_u64(save); uint32_t flags = tok_u32(save);
    struct GfxCombineConsts cc = {0};
    cc.prim[3] = (uint8_t)tok_i(save); cc.env[3] = (uint8_t)tok_i(save);
    cc.lod_frac = (uint8_t)tok_i(save); cc.prim_lod_frac = (uint8_t)tok_i(save);
    cc.alpha_ref = (uint8_t)tok_i(save);
    int depthtest = tok_i(save), preview = tok_i(save);
    int reject = rgds_alpha_proven_reject(key, flags, &cc);
    enum RgdsAlphaPassProof proof = rgds_alpha_pass_proof(key, flags, &cc, depthtest, preview);
    uint32_t variant = UINT32_MAX;
    int lab = rgds_alpha_pass_lab_flags(key, flags, &cc, depthtest, preview, &variant);
    const uint32_t need = RGDS_SHADER_OPT_CC9 | RGDS_SHADER_OPT_ALPHA_THRESHOLD;
    if (reject) {
        assert((flags & need) == need);
        assert(!(flags & (RGDS_SHADER_OPT_ALPHA_PATTERN | RGDS_SHADER_OPT_COPY_ALPHA)));
    }
    if (proof == RGDS_ALPHA_PASS_PROVEN) {
        assert(depthtest && !preview && (flags & need) == need);
        assert(!(flags & (SHADER_OPT_TEXTURE_EDGE | RGDS_SHADER_OPT_ALPHA_DITHER |
            RGDS_SHADER_OPT_ALPHA_PATTERN | RGDS_SHADER_OPT_COPY_ALPHA |
            RGDS_SHADER_OPT_DECAL_COMPARE | RGDS_SHADER_OPT_DEPTH_ONLY | RGDS_SHADER_OPT_KEEP_COLOR)));
    }
    if (!depthtest || preview) assert(proof == RGDS_ALPHA_PASS_EXCLUDED);
    if (lab) {
        assert(proof == RGDS_ALPHA_PASS_PROVEN);
        assert(variant == (flags & ~(RGDS_SHADER_OPT_ALPHA_THRESHOLD |
            RGDS_SHADER_OPT_ALPHA_CYCLE0 | RGDS_SHADER_OPT_COVERAGE32)));
    } else assert(variant == UINT32_MAX);
    printf("AL %u %u %u %08" PRIx32 "\n", reject, (unsigned)proof, lab, variant);
}

static void handle_tex(char **save) {
    uint16_t value = (uint16_t)tok_u32(save);
    int ia16 = tok_i(save);
    uint8_t rgba[4];
    rgds_texture_decode_ci(rgba, ia16 != 0, value);
    printf("TEX %04x %d %02x%02x%02x%02x\n", value, ia16, rgba[0], rgba[1], rgba[2], rgba[3]);
}

static void handle_clip(char **save) {
    float x = f32_bits(tok_u32(save)), y = f32_bits(tok_u32(save));
    float z = f32_bits(tok_u32(save)), w = f32_bits(tok_u32(save));
    int mul = tok_i(save), off = tok_i(save);
    uint8_t oc = native_clip_outcode(x, y, z, w);
    float fog = native_fog_factor(z, w, (int16_t)mul, (int16_t)off);
    int depth_ok = rgds_clip_depth_ok(x, y, z, w);
    assert((oc & 0x10) == 0); /* near bit omitted in F3DZEX2 outcode */
    assert(((oc & 1) != 0) == (x < -w));
    assert(((oc & 2) != 0) == (x > w));
    assert(((oc & 4) != 0) == (y < -w));
    assert(((oc & 8) != 0) == (y > w));
    assert(((oc & 0x20) != 0) == (z > w));
    if (w <= 1e-6f) assert(fog == 255.0f);
    else if (isfinite(z) && isfinite(w)) assert(fog >= 0.0f && fog <= 255.0f);
    if (depth_ok) assert(isfinite(x) && isfinite(y) && isfinite(z) && isfinite(w) && w > 1e-3f && z >= -w && z <= w);
    if (w > 1e-3f && w <= 1e-6f) assert(!depth_ok);
    printf("CL %02x %08x %d\n", oc, bits_f32(fog), depth_ok);
}

/* ---------- replay record ---------- */
static struct RgdsReplayRecord rec;
static struct RgdsRenderStats rec_stats;
static unsigned rec_lines, rec_record_index;
static void rec_init_record(int vanishing) {
    if (rec.vertices || rec.batches || rec.vao || rec.vbo) rgds_record_destroy(&rec, &mock_gl);
    memset(&rec, 0, sizeof rec); memset(&rec_stats, 0, sizeof rec_stats);
    rec.census_enabled = 1;
    rgds_record_begin(&rec, vanishing);
    rec_lines = 0;
}
static void handle_rb(char **save) {
    uint64_t seed = tok_u64(save);
    size_t nverts = (size_t)tok_u32(save);
    unsigned prog = tok_u32(save), raw = tok_u32(save), target = tok_u32(save);
    unsigned pp = tok_u32(save);
    uint8_t alpha_ref = (uint8_t)tok_i(save);
    uint8_t prim = (uint8_t)tok_i(save), env = (uint8_t)tok_i(save);
    uint8_t lod = (uint8_t)tok_i(save), plod = (uint8_t)tok_i(save);
    struct ReplayBatch b = {0};
    assert(prog < MAX_PROGS && prog_defined[prog]);
    b.program = &progs[prog];
    b.cc.prim[3] = prim; b.cc.env[3] = env; b.cc.lod_frac = lod; b.cc.prim_lod_frac = plod;
    b.cc.alpha_ref = alpha_ref;
    for (unsigned i = 0; i < 4; i++) b.cc.fog[i] = (uint8_t)tok_i(save);
    for (unsigned i = 0; i < 4; i++) b.vp[i] = tok_i(save);
    for (unsigned i = 0; i < 4; i++) b.sc[i] = tok_i(save);
    b.sc_on = tok_i(save); b.depthtest = tok_i(save); b.depthmask = tok_i(save);
    b.blend = tok_i(save); b.decal = tok_i(save);
    for (unsigned u = 0; u < 2; u++) {
        GLuint id = tok_u32(save);
        unsigned mode = tok_u32(save);
        b.tex[u] = (struct Tex){ .id = id, .w = 4, .h = 4, .filter = (int)(mode & 3u),
            .cms = (int)((mode >> 2) & 3u), .cmt = (int)((mode >> 4) & 3u),
            .constant = (uint8_t)((mode >> 6) & 1u) };
        b.tex_slot[u] = tok_u32(save);
    }
    assert(nverts == 3 || nverts == 6 || nverts == 9);
    float v[9 * 13], alt[9 * 8];
    for (unsigned i = 0; i < 9 * 13; i++)
        v[i] = (float)((seed + i * 131u) & 4095u) * 0.0625f - 13.0f;
    for (unsigned i = 0; i < 9 * 8; i++)
        alt[i] = (float)((seed * 5u + i * 211u) & 2047u) * 0.125f - 7.0f;
    for (size_t k = 0; k < nverts; k++) {
        v[k * 13 + 6] = v[k * 13 + 4] + (float)((seed + k) & 1u);
        v[k * 13 + 7] = v[k * 13 + 5] + (float)((seed + k * 3u) & 1u);
        v[k * 13 + 12] = 999.0f;
    }
    rec.target = (int)target;
    assert(!rgds_record_prepare_vertices(&rec, 0, mg_fail));
    assert(!rgds_record_prepare_vertices(&rec, 2, mg_fail));
    assert(rgds_record_prepare_vertices(&rec, nverts, mg_fail));
    rec_lines++;
    assert(rgds_record_append(&rec, &b, v, alt, nverts, (int)pp, (int)raw, &rec_stats, mg_fail));
}
static void handle_rend(char **save) {
    (void)save;
    m_vao_gen = m_vbo_gen = m_vao_bind = m_buffer_bind = 0;
    m_attrib_enable = m_attrib_ptr = m_uploads = m_del_vao = m_del_vbo = 0;
    m_upload_bytes = 0; m_uploaded = NULL; m_gl_hash = fnv_init();
    size_t used = rec.nv * sizeof *rec.vertices;
    struct RgdsRenderStats upload_stats = rec_stats;
    if (rec.nv && !rec.vao) {
        rgds_record_upload(&rec, &mock_gl, &upload_stats);
        assert(!rec.recording && !rec.sealed);
        assert(m_upload_bytes == used && m_uploaded == rec.vertices);
        assert(m_attrib_ptr == 5 && m_attrib_enable == 5);
    }
    if (rec.nv) rgds_record_publish_sealed(&rec, &upload_stats);
    struct RgdsReplayRecord *r = &rec;
    size_t sum = 0; unsigned merged = upload_stats.replay_merged_batches;
    for (size_t i = 0; i < r->nb; i++) {
        if (i) assert(r->batches[i].first == r->batches[i - 1].first + r->batches[i - 1].count);
        else assert(r->batches[i].first == 0);
        sum += r->batches[i].count;
        assert(r->batches[i].skip_reason <= SKIP_CONST_ALPHA);
    }
    assert(sum == r->nv);
    assert(r->nb + merged == rec_lines);
    assert(upload_stats.replay_input_batches == rec_lines);
    assert(!r->census_enabled || r->census_total.records == 1);
    if (r->census_enabled) {
        assert(r->census_total.descriptor_bytes == r->nb * sizeof *r->batches);
        assert(r->census_total.vertex_bytes == used);
    }
    uint64_t h = fnv_init();
    fnv_u64(&h, rec_record_index); fnv_u64(&h, r->nv); fnv_u64(&h, r->nb);
    fnv_u64(&h, merged); fnv_u64(&h, upload_stats.replay_input_batches);
    fnv_u64(&h, upload_stats.work.alpha_pass_examined);
    fnv_u64(&h, upload_stats.work.alpha_pass_candidates);
    fnv_u64(&h, upload_stats.work.alpha_pass_candidate_triangles);
    for (size_t i = 0; i < r->nb; i++) {
        const struct ReplayBatch *b = &r->batches[i];
        fnv_u64(&h, (uint64_t)(b->program - progs));
        fnv_u64(&h, b->program->key); fnv_u32(&h, b->program->flags);
        fnv_u32(&h, b->first); fnv_u32(&h, b->count); fnv_u32(&h, b->skip_reason);
        fnv_u32(&h, (uint32_t)b->preview); fnv_u32(&h, (uint32_t)b->vp[0]);
        fnv_u32(&h, (uint32_t)b->sc[0]); fnv_u32(&h, (uint32_t)b->sc[2]);
        fnv_u32(&h, b->tex[0].id); fnv_u32(&h, b->tex[1].id);
        fnv_bytes(&h, b->cc.prim, 4); fnv_bytes(&h, b->cc.env, 4);
        fnv_bytes(&h, b->cc.fog, 4); fnv_u32(&h, b->cc.alpha_ref);
    }
    fnv_bytes(&h, r->vertices, used);
    fnv_u64(&h, m_gl_hash);
    unsigned empty_skip = 0, const_skip = 0, preview_batches = 0;
    for (size_t i = 0; i < r->nb; i++) {
        empty_skip += r->batches[i].skip_reason == SKIP_EMPTY_SCISSOR;
        const_skip += r->batches[i].skip_reason == SKIP_CONST_ALPHA;
        preview_batches += r->batches[i].preview != 0;
    }
    printf("RC %u %llu %llu %llu %llu %llu %llu %u %u %u %016" PRIx64 "\n",
           rec_record_index, (unsigned long long)r->nv, (unsigned long long)r->nb,
           (unsigned long long)merged, (unsigned long long)upload_stats.replay_input_batches,
           (unsigned long long)upload_stats.work.alpha_pass_examined,
           (unsigned long long)upload_stats.work.alpha_pass_candidates,
           empty_skip, const_skip, preview_batches, h);
    rec_record_index++;
}

int main(int argc, char **argv) {
    FILE *f = stdin;
    if (argc == 2) { f = fopen(argv[1], "r"); assert(f); }
    else assert(argc == 1);
    char line[8192];
    while (fgets(line, sizeof line, f)) {
        char *save = NULL;
        char *cmd = strtok_r(line, " \t\r\n", &save);
        if (!cmd || cmd[0] == '#') continue;
        if (!strcmp(cmd, "SH")) handle_shader(&save);
        else if (!strcmp(cmd, "PLAN")) handle_plan(&save);
        else if (!strcmp(cmd, "ALPHA")) handle_alpha(&save);
        else if (!strcmp(cmd, "TEX")) handle_tex(&save);
        else if (!strcmp(cmd, "CLIP")) handle_clip(&save);
        else if (!strcmp(cmd, "PROG")) {
            unsigned idx = tok_u32(&save);
            uint64_t key = tok_u64(&save); uint32_t flags = tok_u32(&save);
            uint32_t ref = tok_u32(&save);
            reset_prog(idx, key, flags, (uint8_t)ref);
            prog_defined[idx] = 1;
        } else if (!strcmp(cmd, "RBEGIN")) {
            int vanishing = tok_i(&save);
            rec_init_record(vanishing);
        } else if (!strcmp(cmd, "RB")) handle_rb(&save);
        else if (!strcmp(cmd, "REND")) handle_rend(&save);
        else { fprintf(stderr, "unknown command %s\n", cmd); return 2; }
    }
    if (f != stdin) fclose(f);
    if (rec.vertices || rec.batches || rec.vao || rec.vbo) rgds_record_destroy(&rec, &mock_gl);
    return 0;
}
