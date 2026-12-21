#include <assert.h>

#include "gfx.h"
#include "play_state.h"
#include "prerender.h"
#include "regs.h"
#include "save.h"
#include "sram.h"

/*
 * Teste executavel de interposicao da previa do Kaleido com --gc-sections.
 *
 * Links against REAL z_kaleido_scope_donor.o (bound with
 * port/native_kaleido_preview_bind.h, making KaleidoScope_ProcessPlayerPreRender
 * weak) and REAL port/native_kaleido.o (no stub for
 * rgds_kaleido_process_player_prerender).
 *
 *   Default (ADAPTER): linked with port/native_kaleido_preview_adapter.o.
 *     Expects sleep=0, filter=0, destroy=1,
 *     destroy_arg == rgds_kaleido_preview_player_pre_render_ptr().
 *
 *   -DVANILLA_TEST (negative): linked WITHOUT adapter.
 *     Expects sleep=1, filter=1, destroy=1,
 *     destroy_arg == rgds_kaleido_preview_player_pre_render_ptr().
 */

static int s_sleep_calls;
static int s_apply_calls;
static int s_destroy_calls;
static PreRender *s_destroy_arg;

/* Globals referenced by unrelated functions inside real native_kaleido.c. */
SaveContext gSaveContext;
static RegEditor sRegEditor;
RegEditor *gRegEditor = &sRegEditor;
Vec3f gSfxDefaultPos;
f32 gSfxDefaultFreqAndVolScale;
s8 gSfxDefaultReverb;

int PortRgds_FastPauseEnabled(void) { return 0; }
int PortRgds_FastSaveEnabled(void) { return 0; }
int PortRgds_FixPauseLREnabled(void) { return 0; }
void Play_SaveSceneFlags(PlayState *play) { (void)play; }
void Sram_WriteSave(SramContext *sramCtx) { (void)sramCtx; }
int PortSram_FlushVerified(void) { return 0; }
void Audio_PlaySfxGeneral(u16 sfxId, Vec3f *pos, u8 token, f32 *freqScale, f32 *vol, s8 *reverbAdd) {
    (void)sfxId;
    (void)pos;
    (void)token;
    (void)freqScale;
    (void)vol;
    (void)reverbAdd;
}

void Sleep_Msec(u32 ms) {
    (void)ms;
    s_sleep_calls++;
}

void PreRender_ApplyFilters(PreRender *preRender) {
    (void)preRender;
    s_apply_calls++;
}

void PreRender_Destroy(PreRender *preRender) {
    s_destroy_calls++;
    s_destroy_arg = preRender;
}

extern PreRender *rgds_kaleido_preview_player_pre_render_ptr(void);
extern void KaleidoScope_ProcessPlayerPreRender(void);

int main(void) {
    PreRender *expected = rgds_kaleido_preview_player_pre_render_ptr();

    assert(expected != 0);
    s_sleep_calls = 0;
    s_apply_calls = 0;
    s_destroy_calls = 0;
    s_destroy_arg = 0;

    KaleidoScope_ProcessPlayerPreRender();

#ifdef VANILLA_TEST
    assert(s_sleep_calls == 1);     /* weak donor calls Sleep_Msec(50) */
    assert(s_apply_calls == 1);     /* weak donor calls PreRender_ApplyFilters */
    assert(s_destroy_calls == 1);   /* weak donor calls PreRender_Destroy */
    assert(s_destroy_arg == expected);
#else
    assert(s_sleep_calls == 0);     /* strong adapter skips Sleep_Msec */
    assert(s_apply_calls == 0);     /* strong adapter skips PreRender_ApplyFilters */
    assert(s_destroy_calls == 1);   /* strong adapter preserves PreRender_Destroy */
    assert(s_destroy_arg == expected);
#endif
    return 0;
}
