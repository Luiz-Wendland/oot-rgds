#!/usr/bin/env python3
"""P1.8: execute actual patched mixer and remaining optional action fragments."""
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(__file__).resolve().parents[1]
donor = pathlib.Path(sys.argv[1])
def read(path):
    return (donor / path).read_text()
def between(s, a, b):
    assert s.count(a) == 1, a
    start = s.index(a)
    return s[start:s.index(b, start)]

effects = (root / "port/native_audio.c").read_text()
mix = between(effects, "void rgds_audio_mix_player(SequencePlayer *p) {", "\n/* Sequence envelopes")
sc = read("src/overlays/actors/ovl_En_Kakasi2/z_en_kakasi2.c")
motion = (root / "port/native_motion.h").read_text()
assert sc.count("OCARINA_MODE_0B") == 1
assert "play->msgCtx.ocarinaMode = OCARINA_MODE_04;" in sc
assert "GET_EVENTCHKINF(EVENTCHKINF_9C)" in sc
scarecrow = between(sc, "if (play->msgCtx.ocarinaMode == OCARINA_MODE_0B)", "\n            if (this->switchFlag >= 0)")
summon_mode = between(motion,"static inline int rgds_summon_mode(","#else")
kz = read("src/overlays/actors/ovl_En_Kz/z_en_kz.c")
assert kz.count("Actor_MoveXZGravity(") == 1
assert "SET_EVENTCHKINF(EVENTCHKINF_GAVE_LETTER_TO_KING_ZORA);" in kz
gameplay = (root / "port/native_gameplay.c").read_text()
# Stop at the function's unindented closing brace, not the end of the module.
king = between(gameplay, "void rgds_king_move(", "\n}") + "\n}"
alarm = between(gameplay,"void rgds_health_sound(","void rgds_switch_focus(")
pl = read("src/overlays/actors/ovl_player_actor/z_player.c")
chest = between(pl, "#ifdef PORT_RGDS_NATIVE\n                extern int PortRgds_FastChestsEnabled", "\n                    Player_AnimPlayOnceAdjusted")
msg = read("src/code/z_message.c")
ocarina = between(msg, "#ifdef PORT_RGDS_NATIVE\n                        {\n                            extern int PortRgds_FastOcarinaEnabled", "\n                        if (msgCtx->ocarinaAction == OCARINA_ACTION_CHECK_NOWARP)")
obj = read("src/overlays/actors/ovl_Obj_Oshihiki/z_obj_oshihiki.c")
assert obj.count("CLAMP_MAX(") == 1
block = between(obj,"    this->pushSpeed += 0.5f;", "\n    pushDistSigned =")
block_limit = between(motion,"static inline float rgds_block_limit(","#elif")
src = r'''
#include "rgds_settings.h"
#include <assert.h>
#include <stdio.h>
#include <stdbool.h>
#include <math.h>
#include <string.h>
#define PORT_RGDS_NATIVE 1
#define Audio_SequencePlayerProcessSound rgds_audio_mix_player
typedef int s32;
typedef float f32;
typedef struct {int enabled;} SequenceChannel;
typedef struct {
    int fadeTimer,state,recalculateVolume,applyBend;
    float fadeVolume,fadeVelocity,fadeVolumeScale,appliedFadeVolume;
    SequenceChannel *channels[16];
} SequencePlayer;
static struct {SequencePlayer seqPlayers[4];} gAudioCtx;
static SequenceChannel channel;
static int recalc_calls,channels_seen,disabled;
static void AudioSeq_SequencePlayerDisable(SequencePlayer *p){(void)p;disabled++;}
static void Audio_SequenceChannelProcessSound(SequenceChannel *c,int recalc,int bend){
    assert(c==&channel);(void)bend;channels_seen++;recalc_calls+=!!recalc;
}
''' + mix + r'''
static void eq(float a,float b){assert(fabsf(a-b)<0.00001f);}
static void init_player(SequencePlayer *p){
    memset(p,0,sizeof *p);p->fadeVolume=1;p->fadeVolumeScale=0.8f;
    for(int i=0;i<16;i++)p->channels[i]=&channel;
}
enum { OCARINA_MODE_0B = 11 };
#define MSGMODE_OCARINA_PLAYING 2
#define OCARINA_ACTION_FREE_PLAY 1
typedef struct {int ocarinaMode,msgMode,ocarinaAction,stateTimer;} Message;
typedef struct {Message msgCtx;} PlayState;
static struct {struct {struct {int scarecrowSpawnSongSet;} info;} save;} gSaveContext;
''' + summon_mode + r'''
static int summon(PlayState *play){
''' + scarecrow + r'''
        return 1;
    }
    return 0;
}
#undef OCARINA_MODE_0B
typedef unsigned short u16;
#define NA_SE_SY_HITPOINT_ALARM 99
static int sound;
static void Sfx_PlaySfxCentered(u16 id){sound=id;}
''' + alarm + r'''
typedef struct {float speed;} Actor;
typedef struct {Actor actor;void (*actionFunc)(void);} EnKz;
static void EnKz_Mweep(void){}
static float moved;
static void Actor_MoveXZGravity(Actor *a){moved=a->speed;}
''' + king + r'''
static void king_speed(EnKz *king){
    float prior=king->actor.speed;
    rgds_king_move(&king->actor);
    assert(moved==prior);
}
#define ITEM_NONE 0
typedef struct {int itemId,gi;} GetItemEntry;
static int obtainable;
static int Item_CheckObtainability(int item){assert(item!=ITEM_NONE);return obtainable;}
static int long_chest(GetItemEntry *giEntry){
''' + chest + r'''
        return 1;
    }
    return 0;
}
static int song_wait(void){
    Message m={0},*msgCtx=&m;
''' + ocarina + r'''
    return m.stateTimer;
}
#define PUSHBLOCK_PUSH 4
''' + block_limit + r'''
typedef struct {float pushSpeed,pushDist;unsigned stateFlags;} Block;
static int Math_StepToF(float *v,float target,float step){
    if(target-*v<=step){*v=target;return 1;}*v+=step;return 0;
}
static int block_tick(Block *this){
    int stopFlag;
''' + block + r'''
    return stopFlag;
}
int main(void){
    struct RgdsCapabilities caps;
    memset(caps.enabled,1,sizeof caps.enabled);
    rgds_settings_set_capabilities(&caps);
    channel.enabled=1;
    for(int i=0;i<4;i++){init_player(&gAudioCtx.seqPlayers[i]);Audio_SequencePlayerProcessSound(&gAudioCtx.seqPlayers[i]);eq(gAudioCtx.seqPlayers[i].appliedFadeVolume,0.8f);}
    assert(rgds_settings_set(RGDS_VOL_MASTER,50));
    assert(rgds_settings_set(RGDS_VOL_MUSIC,20));
    assert(rgds_settings_set(RGDS_VOL_SFX,100));
    for(int i=0;i<4;i++){
        recalc_calls=channels_seen=0;
        SequencePlayer *p=&gAudioCtx.seqPlayers[i];
        Audio_SequencePlayerProcessSound(p);
        eq(p->appliedFadeVolume,i==2?0.4f:0.08f);
        assert(recalc_calls==16&&channels_seen==16&&!p->recalculateVolume);
        recalc_calls=0;Audio_SequencePlayerProcessSound(p);assert(recalc_calls==0);
    }
    SequencePlayer *music=&gAudioCtx.seqPlayers[0],*sfx=&gAudioCtx.seqPlayers[2];
    music->fadeTimer=2;music->fadeVelocity=-0.25f;
    Audio_SequencePlayerProcessSound(music);eq(music->appliedFadeVolume,0.06f);
    Audio_SequencePlayerProcessSound(music);eq(music->appliedFadeVolume,0.04f);
    assert(rgds_settings_set(RGDS_VOL_SFX,0));
    Audio_SequencePlayerProcessSound(sfx);eq(sfx->appliedFadeVolume,0);
    Audio_SequencePlayerProcessSound(music);eq(music->appliedFadeVolume,0.04f);
    init_player(music); /* heap reset with unchanged gain and recalc flag false */
    Audio_SequencePlayerProcessSound(music);eq(music->appliedFadeVolume,0.08f);
    music->fadeTimer=1;music->state=2;music->fadeVelocity=-2;
    Audio_SequencePlayerProcessSound(music);assert(disabled==1);
    SequencePlayer other;init_player(&other);Audio_SequencePlayerProcessSound(&other);eq(other.appliedFadeVolume,0.8f);
    PlayState play={0};play.msgCtx.msgMode=MSGMODE_OCARINA_PLAYING;play.msgCtx.ocarinaAction=OCARINA_ACTION_FREE_PLAY;
    gSaveContext.save.info.scarecrowSpawnSongSet=1;
    assert(!summon(&play));
    assert(rgds_settings_set(RGDS_INSTANT_SCARECROW,1));
    assert(summon(&play));
    gSaveContext.save.info.scarecrowSpawnSongSet=0;assert(!summon(&play));
    gSaveContext.save.info.scarecrowSpawnSongSet=1;play.msgCtx.ocarinaAction=9;assert(!summon(&play));
    play.msgCtx.ocarinaAction=OCARINA_ACTION_FREE_PLAY;play.msgCtx.msgMode=9;assert(!summon(&play));
    play.msgCtx.ocarinaMode=OCARINA_MODE_0B;assert(summon(&play));
    assert(rgds_settings_set(RGDS_LOW_HEALTH_ALARM,0));
    rgds_health_sound(15);rgds_health_sound(99);assert(sound==15);
    assert(rgds_settings_set(RGDS_LOW_HEALTH_ALARM,1));rgds_health_sound(99);assert(sound==99);
    EnKz king={0};king_speed(&king);eq(king.actor.speed,0);
    king.actionFunc=EnKz_Mweep;king_speed(&king);eq(king.actor.speed,0.1f);
    assert(rgds_settings_set(RGDS_FAST_KING_ZORA,1));king_speed(&king);eq(king.actor.speed,0.5f);
    assert(rgds_settings_set(RGDS_FAST_KING_ZORA,0));king_speed(&king);eq(king.actor.speed,0.1f);
    GetItemEntry entry={1,1};obtainable=0;assert(long_chest(&entry));
    entry.gi=-1;assert(!long_chest(&entry));entry.gi=1;
    obtainable=1;assert(!long_chest(&entry));obtainable=0;
    assert(rgds_settings_set(RGDS_FAST_CHESTS,1));assert(!long_chest(&entry));
    assert(song_wait()==20);assert(rgds_settings_set(RGDS_FAST_OCARINA,1));assert(song_wait()==2);
    Block b={0};int ticks=0;while(!block_tick(&b)&&++ticks<30){}assert(ticks<30&&b.pushDist==20);
    int slow=ticks;assert(rgds_settings_set(RGDS_FAST_BLOCK_PUSH,1));
    b=(Block){0};ticks=0;while(!block_tick(&b)&&++ticks<30){}assert(ticks<slow&&b.pushDist==20&&b.stateFlags==PUSHBLOCK_PUSH);
    puts("PASS: native mixer, fades/reset, scarecrow gate, King Zora speed, chest branch, ocarina wait, block endpoint");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="rgds-mixer-actions-") as tmp:
    c=pathlib.Path(tmp)/"fixture.c"
    exe=pathlib.Path(tmp)/"fixture"
    c.write_text(src)
    subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror","-O2",
                    "-I",str(root/"port"),str(c),str(root/"port/rgds_settings.c"),str(root/"port/rgds_settings_store.c"),
                    "-lm","-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
