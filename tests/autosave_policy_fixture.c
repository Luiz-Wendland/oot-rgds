/* Host-only policy tests; no ROM, donor, device or emulator. */
#include "rgds_autosave.h"
#include <assert.h>
#include <stdio.h>

static struct RgdsAutosaveGate safe(void) {
    return (struct RgdsAutosaveGate){
        .enabled=1, .loaded_ok=1, .has_player=1, .health=48,
        .file_num=1, .scene_id=0x55, .entrance_index=0xBB,
        .session_id=42, .interval_seconds=30, .save_on_exit=0
    };
}
int main(void) {
    struct RgdsAutosaveState st;
    struct RgdsAutosaveGate g=safe();
    rgds_autosave_init(&st);
    for (unsigned i=0;i<599;i++)
        assert(rgds_autosave_tick(&st,&g,0,0)==RGDS_AUTOSAVE_NONE);
    assert(rgds_autosave_tick(&st,&g,0,0)==RGDS_AUTOSAVE_PERIODIC);
    assert(st.total_saves==0);
    assert(rgds_autosave_tick(&st,&g,0,0)==RGDS_AUTOSAVE_NONE);
    assert(rgds_autosave_finish(&st,0));
    assert(st.total_saves==0);
    for (unsigned i=0;i<RGDS_AUTOSAVE_COOLDOWN_TICKS-1;i++)
        assert(rgds_autosave_tick(&st,&g,0,0)==RGDS_AUTOSAVE_NONE);
    assert(rgds_autosave_tick(&st,&g,0,0)==RGDS_AUTOSAVE_PERIODIC);
    assert(rgds_autosave_finish(&st,1)&&st.total_saves==1);
    assert(!rgds_autosave_finish(&st,1));

    /* A one-frame event survives cooldown, but cannot cross a slot/session. */
    assert(rgds_autosave_tick(&st,&g,1,0)==RGDS_AUTOSAVE_NONE);
    for(unsigned i=1;i<RGDS_AUTOSAVE_COOLDOWN_TICKS-1;i++)
        assert(rgds_autosave_tick(&st,&g,0,0)==RGDS_AUTOSAVE_NONE);
    assert(rgds_autosave_tick(&st,&g,0,0)==RGDS_AUTOSAVE_EVENT);
    assert(rgds_autosave_finish(&st,0));
    g.session_id++;
    assert(rgds_autosave_tick(&st,&g,0,0)==RGDS_AUTOSAVE_NONE);
    assert(!st.event_latched&&st.ticks_since_save==1&&st.total_saves==0);
    g.file_num=2;
    assert(rgds_autosave_tick(&st,&g,0,0)==RGDS_AUTOSAVE_NONE);
    assert(st.ticks_since_save==1&&st.file_num==2);
    assert(rgds_autosave_tick(&st,&g,0,1)==RGDS_AUTOSAVE_NONE);
    g.save_on_exit=1;
    assert(rgds_autosave_tick(&st,&g,0,1)==RGDS_AUTOSAVE_EXIT);
    assert(rgds_autosave_finish(&st,1));
    assert(rgds_autosave_tick(&st,&g,0,1)==RGDS_AUTOSAVE_NONE);
    g.enabled=0;
    assert(rgds_autosave_tick(&st,&g,0,1)==RGDS_AUTOSAVE_NONE);
    assert(!st.session_id);
    g=safe();
    g.file_num=256; assert(!rgds_autosave_is_safe(&g));
    g.file_num=-1; assert(!rgds_autosave_is_safe(&g));
    g=safe(); g.game_mode=256; assert(!rgds_autosave_is_safe(&g));
    g=safe(); g.entrance_index=-1; assert(!rgds_autosave_is_safe(&g));
    g=safe(); g.entrance_index=0x10000; assert(!rgds_autosave_is_safe(&g));
    g=safe(); g.scene_id=-1; assert(!rgds_autosave_is_safe(&g));
    g=safe(); g.interval_seconds=29; assert(!rgds_autosave_is_safe(&g));
    g=safe(); g.interval_seconds=3601; assert(!rgds_autosave_is_safe(&g));
    g=safe(); g.session_id=0; assert(!rgds_autosave_is_safe(&g));
    puts("autosave policy: configured interval, session binding, retry and exit PASS");
    return 0;
}
