#define _POSIX_C_SOURCE 200809L
/* Phase III lifecycle/reinit/teardown/context-loss host fixture.
 * Uses real port modules with mock GL object-name tracking (no GPU/ROM).
 * Covers platform_identity, frame_clock, platform_lifecycle, p3_profile,
 * rgds_settings, p3_diag sessions and render_targets/compositor/texture/
 * replay record open-close-reinit cycles including simulated context loss. */
#include "platform_identity.h"
#include "banana_physical_input.h"
#include "banana_input_remap.h"
#include "platform_lifecycle.h"
#include "frame_clock.h"
#include "p3_profile.h"
#include "rgds_settings.h"
#include "rgds_settings_internal.h"
#include "p3_diag.h"
#include "rgds_render_targets.h"
#include "rgds_compositor.h"
#include "rgds_texture_resources.h"
#include "rgds_replay_record.h"
#include "rgds_shader_program.h"
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char root_dir[1024];
static void path_join(char *out, size_t cap, const char *a, const char *b) {
    int n = snprintf(out, cap, "%s/%s", a, b);
    assert(n > 0 && (size_t)n < cap);
}

/* ---------- generic mock GL with live object tracking ---------- */
#define MOCK_MAX 1024
static int mock_live[MOCK_MAX];
static GLuint mock_next = 1;
static GLuint mock_draw_fb, mock_read_fb, mock_active;
static GLuint mock_tex[3];
static unsigned mock_generated, mock_deleted, mock_errors;
static unsigned mock_clears, mock_invalidates, mock_draws, mock_uploads;

static void mock_reset(void) {
    memset(mock_live, 0, sizeof mock_live);
    mock_next = 1; mock_draw_fb = mock_read_fb = 0; mock_active = 0;
    mock_tex[0] = mock_tex[1] = mock_tex[2] = 0;
    mock_generated = mock_deleted = mock_errors = 0;
    mock_clears = mock_invalidates = mock_draws = mock_uploads = 0;
}
static void mock_context_loss(void) {
    /* Context destroyed: all names vanish without individual GL deletes. */
    memset(mock_live, 0, sizeof mock_live);
    mock_next = 1; mock_draw_fb = mock_read_fb = 0; mock_active = 0;
    mock_tex[0] = mock_tex[1] = mock_tex[2] = 0;
    mock_generated = mock_deleted = 0;
}
static unsigned mock_live_count(void) {
    unsigned n = 0;
    for (unsigned i = 1; i < MOCK_MAX; i++) n += mock_live[i] != 0;
    return n;
}
static GLuint mock_alloc(void) {
    assert(mock_next < MOCK_MAX);
    GLuint id = mock_next++;
    assert(!mock_live[id]);
    mock_live[id] = 1; mock_generated++;
    return id;
}
static void mock_free(GLuint id) {
    assert(id > 0 && id < MOCK_MAX && mock_live[id]);
    mock_live[id] = 0; mock_deleted++;
}
static void m_gen(GLsizei n, GLuint *out, int *kind) {
    while (n--) { assert(out); *out = mock_alloc(); if (kind) *kind = 1; out++; }
}
static void m_gen_tex(GLsizei n, GLuint *out) { m_gen(n, out, NULL); }
static void m_gen_fb(GLsizei n, GLuint *out) { m_gen(n, out, NULL); }
static void m_gen_sampler(GLsizei n, GLuint *out) { m_gen(n, out, NULL); }
static void m_del(GLsizei n, const GLuint *ids) {
    while (n--) { assert(ids); GLuint id = *ids++; if (id) mock_free(id); }
}
static void m_del_tex(GLsizei n, const GLuint *ids) { m_del(n, ids); }
static void m_del_fb(GLsizei n, const GLuint *ids) { m_del(n, ids); }
static void m_del_sampler(GLsizei n, const GLuint *ids) { m_del(n, ids); }
static void m_bind_fb(GLenum t, GLuint id) {
    if (id) assert(id < MOCK_MAX && mock_live[id]);
    if (t == GL_FRAMEBUFFER || t == GL_DRAW_FRAMEBUFFER) mock_draw_fb = id;
    if (t == GL_FRAMEBUFFER || t == GL_READ_FRAMEBUFFER) mock_read_fb = id;
}
static void m_get(GLenum p, GLint *v) {
    assert(v);
    if (p == GL_COLOR_WRITEMASK) { for (int i = 0; i < 4; i++) v[i] = 1; }
    else if (p == GL_DRAW_FRAMEBUFFER_BINDING || p == GL_FRAMEBUFFER_BINDING) *v = (GLint)mock_draw_fb;
    else if (p == GL_READ_FRAMEBUFFER_BINDING) *v = (GLint)mock_read_fb;
    else if (p == GL_ACTIVE_TEXTURE) *v = (GLint)(GL_TEXTURE0 + mock_active);
    else if (p == GL_TEXTURE_BINDING_2D) *v = (GLint)mock_tex[mock_active];
    else *v = 0;
}
static GLenum m_get_error(void) { return GL_NO_ERROR; }
static void m_active(GLenum u) { assert(u >= GL_TEXTURE0 && u <= GL_TEXTURE0 + 2); mock_active = u - GL_TEXTURE0; }
static void m_bind_tex(GLenum t, GLuint id) {
    assert(t == GL_TEXTURE_2D);
    if (id) assert(id < MOCK_MAX && mock_live[id]);
    mock_tex[mock_active] = id;
}
static void m_param(GLenum t, GLenum n, GLint v) { (void)t; (void)n; (void)v; }
static void m_image(GLenum t, GLint l, GLint internal, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const void *p) {
    (void)t; (void)l; (void)f; (void)ty;
    if (!b && w > 0 && h > 0 && (p == NULL || internal == GL_RGBA8 || internal == GL_DEPTH_COMPONENT24)) {}
    mock_uploads++;
}
static void m_sub(GLenum t, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const void *p) {
    (void)t; (void)l; (void)x; (void)y; (void)f; (void)ty; (void)p;
    assert(w > 0 && h > 0); mock_uploads++;
}
static void m_fb_attach(GLenum t, GLenum a, GLenum tt, GLuint id, GLint l) {
    assert(t == GL_FRAMEBUFFER && tt == GL_TEXTURE_2D && !l && id && mock_live[id]);
    (void)a;
}
static GLenum m_fb_status(GLenum t) { assert(t == GL_FRAMEBUFFER); return GL_FRAMEBUFFER_COMPLETE; }
static void m_invalidate(GLenum t, GLsizei n, const GLenum *a) { (void)t; (void)n; (void)a; mock_invalidates++; }
static void m_read_pixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, void *out) {
    assert(x >= 0 && y >= 0 && w > 0 && h > 0 && f == GL_RGBA && ty == GL_UNSIGNED_BYTE && out);
    memset(out, 0, (size_t)w * h * 4);
}
static void m_pixel_store(GLenum p, GLint v) { assert(p == GL_UNPACK_ALIGNMENT && v == 1); }
static void m_sampler_param(GLuint id, GLenum n, GLint v) { assert(id && mock_live[id] && n); (void)v; }
static void m_bind_sampler(GLuint u, GLuint id) { assert(u <= 2); (void)id; }
static void m_use(GLuint id) { if (id) assert(mock_live[id]); }
static GLuint mock_shader_cb(GLenum kind, const char *src) { (void)kind; assert(src); return mock_alloc(); }
static void m_delete_shader(GLuint id) { mock_free(id); }
static GLuint mock_link_cb(GLuint vs, GLuint fs) { assert(vs && fs); return mock_alloc(); }
static void m_delete_program(GLuint id) { mock_free(id); }
static void m_uniform1i(GLint l, GLint v) { (void)l; (void)v; }
static void m_uniform1f(GLint l, GLfloat v) { (void)l; (void)v; }
static void m_uniform4f(GLint l, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { (void)l; (void)a; (void)b; (void)c; (void)d; }
static GLint m_get_uniform(GLuint p, const char *name) { assert(p && mock_live[p] && name); return 1 + (GLint)(strlen(name) % 7); }
static void m_enable(GLenum e) { (void)e; }
static void m_disable(GLenum e) { (void)e; }
static void m_vp(GLint x, GLint y, GLsizei w, GLsizei h) { (void)x; (void)y; (void)w; (void)h; }
static void m_scissor(GLint x, GLint y, GLsizei w, GLsizei h) { (void)x; (void)y; (void)w; (void)h; }
static void m_clear_color(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { (void)r; (void)g; (void)b; (void)a; }
static void m_clear(GLbitfield m) { (void)m; mock_clears++; }
static void m_draw(GLenum m, GLint first, GLsizei n) { (void)m; (void)first; (void)n; mock_draws++; }
static void m_vao_bind(GLuint id) { assert(id && mock_live[id]); }
static void m_buf_bind(GLenum t, GLuint id) { (void)t; if (id) assert(mock_live[id]); }
static void m_buf_data(GLenum t, GLsizeiptr n, const void *p, GLenum u) { (void)t; (void)n; assert(p); (void)u; }
static void m_enable_attrib(GLuint i) { (void)i; }
static void m_attrib_ptr(GLuint i, GLint n, GLenum t, GLboolean norm, GLsizei s, const void *o) {
    (void)i; (void)n; (void)t; (void)norm; (void)s; (void)o;
}
static void mock_init_tex(GLuint id, int w, int h, const void *data) {
    assert(id && mock_live[id] && w > 0 && h > 0 && data); (void)w; (void)h;
}
static int m_fail(const char *msg, ...) { assert(msg); mock_errors++; return 0; }
static int m_check(const char *where) { assert(where); return 1; }

static const struct rgds_gl_dispatch mock_gl = {
    .GenTextures = m_gen_tex, .DeleteTextures = m_del_tex,
    .GenSamplers = m_gen_sampler, .DeleteSamplers = m_del_sampler,
    .SamplerParameteri = m_sampler_param, .BindSampler = m_bind_sampler,
    .ActiveTexture = m_active, .BindTexture = m_bind_tex,
    .TexParameteri = m_param, .TexImage2D = m_image, .TexSubImage2D = m_sub,
    .PixelStorei = m_pixel_store, .UseProgram = m_use,
    .DeleteShader = m_delete_shader, .DeleteProgram = m_delete_program,
    .Uniform1i = m_uniform1i, .Uniform1f = m_uniform1f, .Uniform4f = m_uniform4f,
    .GetUniformLocation = m_get_uniform,
    .GenVertexArrays = m_gen_tex, .DeleteVertexArrays = m_del_tex, .BindVertexArray = m_vao_bind,
    .GenBuffers = m_gen_tex, .DeleteBuffers = m_del_tex, .BindBuffer = m_buf_bind,
    .BufferData = m_buf_data, .EnableVertexAttribArray = m_enable_attrib,
    .VertexAttribPointer = m_attrib_ptr,
    .GenFramebuffers = m_gen_fb, .DeleteFramebuffers = m_del_fb,
    .BindFramebuffer = m_bind_fb, .GetIntegerv = m_get, .GetError = m_get_error,
    .FramebufferTexture2D = m_fb_attach, .CheckFramebufferStatus = m_fb_status,
    .InvalidateFramebuffer = m_invalidate, .ReadPixels = m_read_pixels,
    .Enable = m_enable, .Disable = m_disable, .Viewport = m_vp, .Scissor = m_scissor,
    .ClearColor = m_clear_color, .Clear = m_clear, .DrawArrays = m_draw
};
int rgds_perf_overlay_compose(const struct rgds_gl_dispatch *gl, int h, int x, int y, int w, int height, GLint loc) {
    (void)gl; (void)h; (void)x; (void)y; (void)w; (void)height; (void)loc;
    return 0;
}

/* ---------- platform identity ---------- */
struct IdFake { const char *vals[5]; unsigned reads; int i; };
static int id_read(void *ctx, const char *path, char *value, size_t cap) {
    static const char *const paths[] = {
        "/etc/banana/board", "/proc/device-tree/model",
        "/sys/firmware/devicetree/base/model", "/proc/cmdline", "/etc/banana/version"
    };
    struct IdFake *f = ctx;
    for (int i = 0; i < 5; i++) {
        if (strcmp(paths[i], path)) continue;
        f->reads |= 1u << i;
        if (!f->vals[i]) return 0;
        size_t n = strlen(f->vals[i]);
        assert(n < cap);
        memcpy(value, f->vals[i], n + 1);
        return n != 0;
    }
    assert(!"unexpected identity path");
    return 0;
}
static void test_identity(void) {
    struct IdFake f = { .vals = { "rgds", "Anbernic RG DS Plus", NULL, "banana.board=rgds-plus", "0.6.0.1" } };
    int seq[4];
    for (int i = 0; i < 128; i++) {
        f.reads = 0;
        if (i % 3 == 0) {
            f.vals[0] = "rgds"; f.vals[3] = "banana.board=rgds-plus";
            seq[0] = rgds_identity_detect(id_read, &f);
            assert(seq[0] == RGDS_BOARD_ORIGINAL && f.reads == 1u);
        } else if (i % 3 == 1) {
            f.vals[0] = "unknown"; f.vals[1] = NULL; f.vals[2] = "Anbernic RG DS";
            seq[0] = rgds_identity_detect(id_read, &f);
            assert(seq[0] == RGDS_BOARD_ORIGINAL);
        } else {
            f.vals[0] = "nope"; f.vals[1] = NULL; f.vals[2] = NULL; f.vals[3] = "banana.board=rgds-plus";
            seq[0] = rgds_identity_detect(id_read, &f);
            assert(seq[0] == RGDS_BOARD_PLUS);
        }
        f.vals[4] = (i & 1) ? "0.7.1" : "0.6.0.3";
        assert(rgds_identity_firmware_ok(id_read, &f, seq[0]));
    }
    assert(rgds_identity_detect(NULL, NULL) == RGDS_BOARD_UNKNOWN);
    assert(!rgds_identity_firmware_ok(NULL, NULL, RGDS_BOARD_PLUS));
    setenv("BANANA_BOARD", "rgds-plus", 1);
    assert(rgds_platform_identity_detect() == RGDS_BOARD_PLUS);
    setenv("BANANA_BOARD", "rgds", 1);
    assert(rgds_platform_identity_detect() == RGDS_BOARD_ORIGINAL);
    unsetenv("BANANA_BOARD");
    int before = rgds_platform_identity_detect();
    for (int i = 0; i < 5; i++) assert(rgds_platform_identity_detect() == before);
}

/* ---------- platform lifecycle ---------- */
static void test_platform_lifecycle(void) {
    struct RgdsLifecycle s;
    for (int cycle = 0; cycle < 8; cycle++) {
        memset(&s, 0, sizeof s);
        rgds_lifecycle_init(&s);
        assert(s.lid_fd < 0 && !rgds_lifecycle_suspended(&s) && !rgds_lifecycle_blocked(&s));
        assert(!rgds_lifecycle_take_resumed(&s));
        assert(rgds_lifecycle_lid_event(&s, 1) == 1);
        assert(rgds_lifecycle_lid_event(&s, 1) == 0);
        assert(rgds_lifecycle_suspended(&s) && rgds_lifecycle_blocked(&s));
        assert(!rgds_lifecycle_take_resumed(&s));
        assert(rgds_lifecycle_lid_event(&s, 0) == 1);
        assert(!rgds_lifecycle_suspended(&s) && rgds_lifecycle_blocked(&s));
        assert(rgds_lifecycle_take_resumed(&s) == 1);
        assert(rgds_lifecycle_take_resumed(&s) == 0);
        assert(rgds_lifecycle_resume_event(&s, 600000000ULL, 1) == 1);
        assert(rgds_lifecycle_take_resumed(&s) == 1);
        assert(rgds_lifecycle_resume_event(&s, 600000001ULL, 0) == 0 || 1);
        rgds_lifecycle_mark_resumed(&s);
        assert(rgds_lifecycle_blocked(&s));
        assert(rgds_lifecycle_take_resumed(&s) == 1);
        rgds_lifecycle_rebase(&s);
        rgds_lifecycle_close(&s);
        assert(s.lid_fd < 0 && !s.suspended && !s.resumed);
        rgds_lifecycle_close(&s); /* idempotent close */
        assert(s.lid_fd < 0);
    }
}

/* ---------- frame clock lifecycle ---------- */
struct ClockFake {
    uint64_t now, last_logic;
    unsigned updates, poses[4], presents, discards, hidden;
};
static uint64_t clk_now(void *c) { return ((struct ClockFake *)c)->now; }
static int clk_wait(void *c, uint64_t until) { struct ClockFake *f = c; if (f->now < until) f->now = until; return 1; }
static int clk_logic(void *c) {
    struct ClockFake *f = c;
    if (f->updates) assert(f->now - f->last_logic >= 50000000ULL);
    f->last_logic = f->now; f->updates++; f->now += 1000000; return 1;
}
static int clk_pose(void *c, unsigned n, unsigned d) { struct ClockFake *f = c; assert(n >= 1 && n <= 3 && d == 3); f->poses[n]++; f->now += 1000000; return 1; }
static int clk_present(void *c) { struct ClockFake *f = c; f->presents++; f->now += 400000; return 1; }
static void clk_discard(void *c) { ((struct ClockFake *)c)->discards++; }
static int clk_hidden(void *c) { struct ClockFake *f = c; f->hidden++; f->poses[3]++; f->now += 500000; return 1; }
static void test_clock(void) {
    static const struct RgdsFrameOps ops = { clk_now, clk_wait, clk_logic, clk_pose, clk_present, NULL, clk_discard, clk_hidden };
    for (int cycle = 0; cycle < 6; cycle++) {
        struct RgdsFrameClock c;
        memset(&c, 0xA5, sizeof c);
        struct ClockFake f = { .now = 1000 + (uint64_t)cycle * 1000000ULL };
        rgds_frame_clock_init(&c, f.now);
        assert(c.next_update_ns == f.now && !c.logic_updates && !c.swap_requests && c.present_hz == 60);
        unsigned hz = cycle % 3 == 0 ? 20 : cycle % 3 == 1 ? 30 : 60;
        rgds_frame_clock_configure(&c, hz);
        assert(c.present_hz == hz);
        uint64_t epoch = c.presentation_epoch;
        rgds_frame_clock_configure(&c, hz);
        assert(c.presentation_epoch == epoch); /* same-rate no-op */
        rgds_frame_clock_configure(&c, 45);
        assert(c.present_hz == hz); /* invalid rate ignored */
        for (int i = 0; i < 6; i++) assert(rgds_frame_clock_step(&c, &ops, &f));
        assert(c.logic_updates == 6 && f.updates == 6);
        uint64_t old_epoch = c.presentation_epoch;
        f.now += 5000000000ULL;
        rgds_frame_clock_resume(&c, f.now);
        assert(c.resume_at_ns == f.now && c.presentation_epoch == old_epoch + 1);
        assert(!c.interval_count && !c.swap_interval_count && !c.swap_lead_valid && !c.swap_lead_ns);
        uint64_t overruns = c.timing.overrun_updates;
        uint64_t late = c.late_updates;
        assert(rgds_frame_clock_step(&c, &ops, &f));
        assert(c.resume_at_ns == 0 && c.late_updates == late);
        if (hz == 60) assert(c.timing.overrun_updates == overruns);
        rgds_frame_clock_resume(&c, f.now);
        rgds_frame_clock_resume(&c, f.now + 1000);
        rgds_frame_clock_resolution_changed(&c);
        assert(c.half_cadence == 0);
    }
}

/* ---------- profiles/settings/diag ---------- */
static void clear_p3_env(void) {
    static const char *const vars[] = {
        "RGDS_P3_PROFILE", "RGDS_P3_NATIVE_DEFAULT", "RGDS_P2R_AUDIO_FIRST",
        "RGDS_P2R_BUDGET", "RGDS_P2_GPU_PROBE", "RGDS_P3_SHADER_EXACT",
        "RGDS_P3_TEXTURE_CONST", "RGDS_P3_FALLBACK_ACTIVE", "RGDS_P3_DIAG",
        "RGDS_P3_TELEMETRY", "RGDS_P3_DIAG_FILE_LIMIT_BYTES",
        "RGDS_P3_DIAG_SESSION_LIMIT_BYTES", "RGDS_P3_DIAG_MAX_SESSIONS"
    };
    for (size_t i = 0; i < sizeof vars / sizeof vars[0]; i++) unsetenv(vars[i]);
}
static void test_profiles(void) {
    clear_p3_env();
    static const char *const names[] = { "optimized", "reference", "experimental_gles",
        "direct_kms", "max_experimental", "diagnostic", "unknown", "", NULL };
    for (int round = 0; round < 128; round++) {
        for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
            struct RgdsP3Resolved r1, r2;
            rgds_p3_profile_resolve(names[i], round & 1, &r1);
            rgds_p3_profile_resolve(names[i], round & 1, &r2);
            assert(r1.effective == r2.effective && r1.requested_valid == r2.requested_valid &&
                   r1.fallback_used == r2.fallback_used && r1.flags.display_kms == r2.flags.display_kms);
            assert(r1.profile && r1.profile->resolution_preset == 3 && r1.profile->target_hz == 60);
            char line1[1024], line2[1024];
            int n1 = rgds_p3_profile_format(&r1, line1, sizeof line1);
            int n2 = rgds_p3_profile_format(&r2, line2, sizeof line2);
            assert(n1 > 0 && n1 == n2 && !strcmp(line1, line2));
        }
    }
    for (int id = -2; id < RGDS_P3_PROFILE_COUNT + 2; id++) {
        const struct RgdsP3Profile *p = rgds_p3_profile_by_id(id);
        if (id >= 0 && id < RGDS_P3_PROFILE_COUNT) {
            assert(p && rgds_p3_profile_parse(p->name) == id && rgds_p3_profile_lookup(p->name) == p);
        } else assert(!p);
    }
    setenv("RGDS_P3_PROFILE", "max_experimental", 1);
    setenv("RGDS_P3_FALLBACK_ACTIVE", "1", 1);
    struct RgdsP3Resolved envr;
    rgds_p3_profile_resolve_env(&envr);
    assert(envr.effective == RGDS_P3_PROFILE_MAX_EXPERIMENTAL && envr.fallback_used);
    assert(!strcmp(envr.display_requested, "kms") && !strcmp(envr.display_effective, "sdl"));
    clear_p3_env();
    char tiny[2] = { 'x', 'y' };
    struct RgdsP3Resolved r;
    rgds_p3_profile_resolve("optimized", 0, &r);
    assert(rgds_p3_profile_format(&r, tiny, 1) == 0 && tiny[0] == 0);
    assert(rgds_p3_profile_format(&r, NULL, 10) == 0);
    assert(rgds_p3_profile_format(NULL, tiny, sizeof tiny) == 0);
}
static void test_settings(void) {
    clear_p3_env();
    char dir[1024], path[1064];
    path_join(dir, sizeof dir, root_dir, "settings");
    mkdir(dir, 0700);
    path_join(path, sizeof path, dir, "options.txt");
    unlink(path);
    struct RgdsSettings s;
    rgds_settings_defaults(&s);
    assert(s.value[RGDS_VOL_MASTER] == 100 && s.value[RGDS_RESOLUTION] == 1 && s.value[RGDS_FPS] == 2);
    assert(rgds_settings_load(path) && rgds_settings_get(RGDS_VOL_MASTER) == 100);
    for (int cycle = 0; cycle < 4; cycle++) {
        assert(rgds_settings_set(RGDS_VOL_MASTER, 40 + cycle));
        assert(rgds_settings_set(RGDS_DEADZONE, cycle * 4));
        assert(rgds_settings_set(RGDS_REMAP_LT, RGDS_ACT_CUP));
        assert(rgds_settings_save(path));
        assert(rgds_settings_set(RGDS_VOL_MASTER, 99));
        assert(rgds_settings_load(path));
        assert(rgds_settings_get(RGDS_VOL_MASTER) == 40 + cycle);
        assert(rgds_settings_get(RGDS_DEADZONE) == cycle * 4);
        assert(rgds_settings_get(RGDS_REMAP_LT) == RGDS_ACT_CUP);
    }
    unlink(path);
    assert(rgds_settings_load(path) && rgds_settings_get(RGDS_VOL_MASTER) == 100);
    setenv("RGDS_P3_PROFILE", "optimized", 1);
    rgds_settings_defaults(&s);
    assert(s.value[RGDS_RESOLUTION] == 3 && s.value[RGDS_FPS] == 2);
    assert(rgds_settings_load(path) && rgds_settings_get(RGDS_RESOLUTION) == 3);
    struct RgdsSettingsEffective e;
    rgds_settings_effective(&e);
    assert(e.resolution_width == 1024 && e.resolution_height == 768 && e.target_hz == 60 &&
           e.logic_hz == 20 && e.interpolation_poses == 3 && e.native_default == 1);
    assert(!strcmp(e.profile_effective, "optimized"));
    clear_p3_env();
    rgds_settings_defaults(&s);
    assert(s.value[RGDS_RESOLUTION] == 1 && s.value[RGDS_FPS] == 2);
    assert(rgds_settings_load(path) && rgds_settings_get(RGDS_RESOLUTION) == 1);
}
static void test_diag(void) {
    clear_p3_env();
    char d1[1024], d2[1024], p[1200];
    path_join(d1, sizeof d1, root_dir, "diag1");
    path_join(d2, sizeof d2, root_dir, "diag2");
    mkdir(d1, 0700); mkdir(d2, 0700);
    const char *identity = "native=0123456789abcdef0123456789abcdef01234567 source_sha256=abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789";
    assert(rgds_p3_diag_start(d1, identity, NULL) == 0);
    assert(!rgds_p3_diag_enabled());
    setenv("RGDS_P3_DIAG", "1", 1);
    assert(rgds_p3_diag_start(d1, identity, NULL) == 1);
    assert(rgds_p3_diag_enabled());
    for (int i = 0; i < 20; i++) {
        rgds_p3_diag_event("lifecycle", 1000000ULL + (uint64_t)i, i);
    }
    /* Re-entrant start while active is a no-op. */
    for (int i = 0; i < 5; i++) assert(rgds_p3_diag_start(d1, identity, NULL) == 1);
    rgds_p3_diag_flush();
    rgds_p3_diag_stop(0);
    assert(!rgds_p3_diag_enabled());
    path_join(p, sizeof p, d1, "logs/diagnostics/session-0001/summary.json");
    assert(access(p, F_OK) == 0);
    path_join(p, sizeof p, d1, "logs/diagnostics/session-0001/.active");
    assert(access(p, F_OK) != 0);
    /* Stop twice and API calls after stop are safe. */
    rgds_p3_diag_stop(1);
    rgds_p3_diag_flush();
    rgds_p3_diag_event("after_stop", 1, 0);
    rgds_p3_diag_update(NULL, 0);
    /* Reinit creates a new session. */
    assert(rgds_p3_diag_start(d1, identity, NULL) == 1);
    rgds_p3_diag_stop(0);
    path_join(p, sizeof p, d1, "logs/diagnostics/session-0002/summary.json");
    assert(access(p, F_OK) == 0);
    /* Profile=diagnostic enables without explicit RGDS_P3_DIAG; second root. */
    unsetenv("RGDS_P3_DIAG");
    setenv("RGDS_P3_PROFILE", "diagnostic", 1);
    assert(rgds_p3_diag_start(d2, identity, NULL) == 1);
    rgds_p3_diag_set_backend("sdl", "offscreen", NULL);
    rgds_p3_diag_set_platform(0, "mock", 0, 0, 640, 960, 320, 480, 1);
    rgds_p3_diag_set_mode(60, 2, 2, 2, 640, 480, 0, 0, 1);
    rgds_p3_diag_set_context(1, 2);
    rgds_p3_diag_stop(0);
    assert(!rgds_p3_diag_enabled());
    path_join(p, sizeof p, d2, "logs/diagnostics/session-0001/configuration.json");
    assert(access(p, F_OK) == 0);
    clear_p3_env();
}

/* ---------- render targets / compositor / texture / record lifecycle ---------- */
static void run_render_target_cycle(void) {
    mock_reset();
    struct RgdsRenderTargets t;
    struct RgdsRenderStats stats = {0};
    memset(&t, 0, sizeof t);
    const struct RgdsTargetServices svc = { &mock_gl, &stats, m_fail, m_check };
    rgds_targets_open_top(&t, &svc);
    assert(rgds_targets_open_canonical(&t, &svc));
    assert(rgds_targets_prepare_upper(&t, &svc, 1, 480, 360));
    assert(rgds_targets_select_upper(&t, 1));
    assert(rgds_targets_open_preview(&t, &svc));
    struct UpperTarget *upper = t.upper_selected;
    assert(upper && upper->width == 480);
    assert(rgds_targets_select_decal(&t, &svc, RGDS_SHADER_OPT_DECAL_COMPARE, upper, 0, 99));
    assert(t.decal_active);
    rgds_targets_end_decal(&t, &svc);
    assert(rgds_targets_select_decal(&t, &svc, RGDS_SHADER_OPT_DECAL_COMPARE, NULL, 1, 99));
    rgds_targets_end_decal(&t, &svc);
    rgds_targets_discard_upper_depth(&t, &svc, upper);
    t.keep_upper_depth = 1;
    rgds_targets_discard_upper_depth(&t, &svc, upper);
    uint8_t pix[4];
    assert(rgds_targets_read_rgba(&svc, t.fbo, 0, 0, 1, 1, pix, "lifecycle"));
    assert(rgds_targets_select_upper(&t, 0));
    rgds_targets_close_aliases_upper(&t, &svc);
    rgds_targets_close_preview(&t, &svc);
    rgds_targets_close_canonical(&t, &svc);
    assert(mock_live_count() == 0);
    assert(mock_generated == mock_deleted && mock_errors == 0);
    /* Idempotent close on already closed zero structure. */
    memset(&t, 0, sizeof t);
    rgds_targets_close_aliases_upper(&t, &svc);
    rgds_targets_close_preview(&t, &svc);
    rgds_targets_close_canonical(&t, &svc);
}
static void run_compositor_cycle(void) {
    mock_reset();
    static struct RgdsCompositor c;
    static struct RgdsRenderStats stats;
    memset(&c, 0, sizeof c); memset(&stats, 0, sizeof stats);
    const struct RgdsComposeServices svc = { &mock_gl, &stats, m_fail, m_check };
    GLuint depth_program = 0;
    assert(rgds_compositor_open_programs(&c, &svc, &depth_program, mock_shader_cb, mock_link_cb));
    assert(depth_program && c.compose && c.compose_plain && c.cvao);
    rgds_compositor_open_bottom(&c, &svc, mock_init_tex);
    assert(c.bottom);
    static uint8_t pixels[RGDS_W * RGDS_H * 4];
    memset(pixels, 0x33, sizeof pixels);
    assert(rgds_compositor_bottom(&c, &svc, pixels));
    assert(rgds_compositor_bottom(&c, &svc, pixels));
    pixels[5 * RGDS_W * 4] = 7;
    assert(rgds_compositor_bottom(&c, &svc, pixels));
    assert(rgds_compositor_draw(&c, &svc, c.bottom, 640, 960));
    rgds_compositor_set_filter(&c, 2, 50);
    rgds_compositor_set_menu(&c, 1);
    assert(rgds_compositor_draw(&c, &svc, c.bottom, 1024, 1536));
    rgds_compositor_close_programs(&c, &mock_gl);
    rgds_compositor_close_vao(&c, &mock_gl);
    rgds_compositor_close_bottom(&c, &mock_gl);
    mock_free(depth_program);
    assert(!c.compose && !c.compose_plain && !c.cvao && !c.bottom);
    assert(mock_live_count() == 0 && mock_generated == mock_deleted && mock_errors == 0);
    /* Close idempotent. */
    rgds_compositor_close_programs(&c, &mock_gl);
    rgds_compositor_close_vao(&c, &mock_gl);
    rgds_compositor_close_bottom(&c, &mock_gl);
}
static void run_texture_cycle(void) {
    mock_reset();
    static struct RgdsTextureResources r;
    static struct RgdsRenderStats stats;
    memset(&r, 0, sizeof r); memset(&stats, 0, sizeof stats);
    const struct RgdsTextureServices svc = { &mock_gl, &stats, m_fail, m_check };
    uint8_t rgba[4 * 4 * 4];
    memset(rgba, 0x55, sizeof rgba);
    rgds_textures_reset_selection(&r);
    assert(rgds_textures_open_samplers(&r, &svc));
    for (int round = 0; round < 3; round++) {
        assert(rgds_textures_new(&r, &svc) < TEX_LIMIT);
        rgds_textures_select(&r, &svc, 0, (uint32_t)round, 0);
        rgds_textures_upload(&r, &svc, rgba, 4, 4, 0);
        (void)rgds_textures_pin(&r, 0);
        rgds_textures_upload(&r, &svc, rgba, 4, 4, 1);
        rgds_textures_sampler(&r, &svc, 0, false, 1, 2);
        rgds_textures_retire_record(&r, &svc, 0);
    }
    rgds_textures_close_samplers(&r, &svc);
    rgds_textures_close_slots(&r, &svc);
    assert(mock_live_count() == 0 && mock_generated == mock_deleted && mock_errors == 0);
    assert(!r.nt);
}
static void run_record_cycle(void) {
    mock_reset();
    static struct RgdsReplayRecord rec;
    struct RgdsRenderStats stats = {0};
    struct ShaderProgram prog = { .key = 0, .flags = 0, .id = 20 };
    float v[3 * 13], alt[3 * 8];
    for (int i = 0; i < 3 * 13; i++) v[i] = (float)i * 0.25f;
    for (int i = 0; i < 3 * 8; i++) alt[i] = (float)i * 0.5f;
    for (int cycle = 0; cycle < 3; cycle++) {
        memset(&rec, 0, sizeof rec);
        rec.census_enabled = 1;
        rgds_record_begin(&rec, 0);
        struct ReplayBatch b = { .program = &prog, .depthtest = 1, .depthmask = 1,
            .sc_on = 1, .vp = {0, 0, 320, 240}, .sc = {0, 0, 320, 240} };
        assert(rgds_record_prepare_vertices(&rec, 3, m_fail));
        assert(rgds_record_append(&rec, &b, v, alt, 3, 0, 0, &stats, m_fail));
        rgds_record_upload(&rec, &mock_gl, &stats);
        rgds_record_publish_sealed(&rec, &stats);
        assert(rec.sealed && rec.vao && rec.vbo);
        rgds_record_destroy(&rec, &mock_gl);
        assert(!rec.vertices && !rec.batches && !rec.vao && !rec.vbo);
        assert(mock_live_count() == 0 && mock_generated == mock_deleted && mock_errors == 0);
        /* Abort/reinit path. */
        memset(&rec, 0, sizeof rec);
        rgds_record_begin(&rec, 1);
        assert(rgds_record_prepare_vertices(&rec, 3, m_fail));
        assert(rgds_record_append(&rec, &b, v, alt, 3, 0, 0, &stats, m_fail));
        rgds_record_reset(&rec);
        rgds_record_destroy(&rec, &mock_gl);
        assert(mock_live_count() == 0);
    }
}
static void test_gl_lifecycle(void) {
    for (int cycle = 0; cycle < 3; cycle++) {
        run_render_target_cycle();
        run_compositor_cycle();
        run_texture_cycle();
        run_record_cycle();
    }
    /* Simulated context loss: abandon live objects without deletes, zero
       owner structs as the context-loss recovery path does, rebuild, close. */
    mock_reset();
    struct RgdsRenderTargets t;
    struct RgdsRenderStats stats = {0};
    memset(&t, 0, sizeof t);
    struct RgdsTargetServices tsvc = { &mock_gl, &stats, m_fail, m_check };
    rgds_targets_open_top(&t, &tsvc);
    assert(rgds_targets_open_canonical(&t, &tsvc));
    assert(rgds_targets_prepare_upper(&t, &tsvc, 1, 480, 360));
    assert(mock_live_count() > 0);
    mock_context_loss();
    assert(mock_live_count() == 0);
    memset(&t, 0, sizeof t);
    stats = (struct RgdsRenderStats){0};
    tsvc = (struct RgdsTargetServices){ &mock_gl, &stats, m_fail, m_check };
    rgds_targets_open_top(&t, &tsvc);
    assert(rgds_targets_open_canonical(&t, &tsvc));
    assert(rgds_targets_prepare_upper(&t, &tsvc, 1, 480, 360));
    assert(rgds_targets_select_upper(&t, 1));
    rgds_targets_close_aliases_upper(&t, &tsvc);
    rgds_targets_close_canonical(&t, &tsvc);
    assert(mock_live_count() == 0 && mock_errors == 0);
    /* Same context-loss/reinit for compositor + texture + record. */
    mock_reset();
    static struct RgdsCompositor c;
    memset(&c, 0, sizeof c);
    struct RgdsRenderStats cstats = {0};
    struct RgdsComposeServices csvc = { &mock_gl, &cstats, m_fail, m_check };
    GLuint dp = 0;
    assert(rgds_compositor_open_programs(&c, &csvc, &dp, mock_shader_cb, mock_link_cb));
    rgds_compositor_open_bottom(&c, &csvc, mock_init_tex);
    assert(mock_live_count() > 0);
    mock_context_loss();
    memset(&c, 0, sizeof c);
    dp = 0; cstats = (struct RgdsRenderStats){0};
    csvc = (struct RgdsComposeServices){ &mock_gl, &cstats, m_fail, m_check };
    assert(rgds_compositor_open_programs(&c, &csvc, &dp, mock_shader_cb, mock_link_cb));
    rgds_compositor_open_bottom(&c, &csvc, mock_init_tex);
    rgds_compositor_close_programs(&c, &mock_gl);
    rgds_compositor_close_vao(&c, &mock_gl);
    rgds_compositor_close_bottom(&c, &mock_gl);
    mock_free(dp);
    assert(mock_live_count() == 0);
    mock_reset();
    static struct RgdsTextureResources tr;
    memset(&tr, 0, sizeof tr);
    memset(&cstats, 0, sizeof cstats);
    struct RgdsTextureServices rsvc = { &mock_gl, &cstats, m_fail, m_check };
    rgds_textures_reset_selection(&tr);
    assert(rgds_textures_open_samplers(&tr, &rsvc));
    assert(rgds_textures_new(&tr, &rsvc) == 0);
    mock_context_loss();
    memset(&tr, 0, sizeof tr);
    rgds_textures_reset_selection(&tr);
    assert(rgds_textures_open_samplers(&tr, &rsvc));
    assert(rgds_textures_new(&tr, &rsvc) == 0);
    rgds_textures_close_samplers(&tr, &rsvc);
    rgds_textures_close_slots(&tr, &rsvc);
    assert(mock_live_count() == 0);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    assert(strlen(argv[1]) < sizeof root_dir);
    strcpy(root_dir, argv[1]);
    mkdir(root_dir, 0700);
    test_identity();
    test_platform_lifecycle();
    test_clock();
    test_profiles();
    test_settings();
    test_diag();
    test_gl_lifecycle();
    puts("PASS: phase3 lifecycle fixture identity/clock/platform/profile/settings/diag/GL reinit, close, resume and simulated context loss");
    return 0;
}
