#include "ultra64.h"
#include "ultra64/abi.h"
#include "ultra64/gs2dex.h"
#include "scene.h"
#define SIZE(t,n) _Static_assert(sizeof(t)==(n),#t " size")
#define OFF(t,f,n) _Static_assert(offsetof(t,f)==(n),#t "." #f)
SIZE(void*,8); SIZE(uintptr_t,8); SIZE(s32,4); SIZE(Gfx,8);
SIZE(Vtx,16); SIZE(Mtx,64); SIZE(Acmd,8); SIZE(TexRect,16);
SIZE(uObjBg,40); SIZE(uObjBg_t,40); SIZE(uObjScaleBg_t,40);
OFF(uObjBg_t,imagePtr,16); OFF(uObjBg_t,imageLoad,20); OFF(uObjBg_t,tmemSize,38);
OFF(uObjScaleBg_t,imagePtr,16); OFF(uObjScaleBg_t,imageYorig,32);
SIZE(uObjTxtr,24); SIZE(uObjTxSprite,48); OFF(uObjTxtrBlock_t,image,4);
SIZE(OSMesg,8); SIZE(OSMesgQueue,40); OFF(OSMesgQueue,msg,32);
SIZE(SceneCmd,16); OFF(SCmdBase,data2,8); OFF(SCmdActorEntryList,data,8);
OFF(SCmdRoomList,data,8); OFF(SCmdSpecialFiles,keepObjectId,8);
OFF(SCmdWindSettings,x,11); OFF(SCmdTimeSettings,hour,11);
OFF(SCmdSkyboxSettings,skyboxId,11); OFF(SCmdSkyboxDisables,skyboxDisabled,11);
OFF(SCmdSoundSettings,seqId,8); OFF(SCmdSoundSettings,natureAmbienceId,9);
OFF(SCmdEchoSettings,echo,8);
_Static_assert(UINTPTR_MAX == __UINTPTR_MAX__,"uintptr range");
static ActorEntry actors[1];
static SceneCmd cmds[] = {
    SCENE_CMD_ACTOR_LIST(1,actors), SCENE_CMD_WIND_SETTINGS(11,22,33,44),
    SCENE_CMD_TIME_SETTINGS(12,34,5), SCENE_CMD_SKYBOX_SETTINGS(1,2,3),
    SCENE_CMD_SKYBOX_DISABLES(1,0), SCENE_CMD_SOUND_SETTINGS(2,3,4),
    SCENE_CMD_ECHO_SETTINGS(7), SCENE_CMD_SPECIAL_FILES(1,0x1234), SCENE_CMD_END()
};
static Vtx vtx[3];
static Mtx mat;
static u64 tex[4];
static Gfx child[]={gsSPEndDisplayList()};
/* The linker patches data after compilation, so read those words through
 * volatile in this fixture rather than folding the zero placeholder. */
static volatile Gfx dl[]={
    gsSPVertex(vtx,3,0),gsSPMatrix(&mat,G_MTX_MODELVIEW|G_MTX_LOAD|G_MTX_NOPUSH),
    gsDPSetTextureImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,1,tex),
    gsSPDisplayList(child),gsSPVertex((void*)0x06000010u,3,0),
    gsSPNoOp(),gsSPEndDisplayList()
};
#ifdef BAD_STATIC
static Gfx bad[] __attribute__((used)) = {gsSPVertex((void*)0x100000000ULL,3,0)};
#endif
int main(int argc,char **argv){
    Gfx dyn;
    (void)argv;
    Acmd audio;
    Acmd packets[8], *cursor = packets;
    static const u32 words[] = {
        0x01020000, 0x17010000, 0x14030120, 0x15040240,
        0x0501abcd, 0x0f000000, 0x0b001234, 0x07020030
    };
    unsigned i;
    if(argc>1){
        if(argv[1][0]=='a'){ aLoadBuffer(&audio,(void*)0x100000000ULL,0,16);return 0; }
        gSPVertex(&dyn,(void*)0x100000000ULL,3,0);return 0;
    }
    aLoadBuffer(&audio,tex,0,16);
    if(audio.words.w1!=(uintptr_t)tex)return 8;
    aSaveBuffer(&audio,0,tex,16);
    if(audio.words.w1!=(uintptr_t)tex)return 9;
    aADPCMdec(&audio,0,tex);
    if(audio.words.w1!=(uintptr_t)tex)return 10;
    aADPCMdec(cursor++,2,tex);
    aS8Dec(cursor++,1,tex);
    aLoadBuffer(cursor++,tex,0x120,48);
    aSaveBuffer(cursor++,0x240,tex,64);
    aResample(cursor++,1,0xabcd,tex);
    aSetLoop(cursor++,tex);
    aLoadADPCM(cursor++,0x1234,tex);
    aFilter(cursor++,2,48,tex);
    if(cursor!=packets+8)return 20;
    for(i=0;i<8;i++)
        if(packets[i].words.w0!=words[i]||packets[i].words.w1!=(uintptr_t)tex)return 21+i;
    if(K0_TO_PHYS((uintptr_t)0x100000000ULL)!=(uintptr_t)0x100000000ULL)return 11;
    gSPVertex(&dyn,vtx,3,0);
    if(dl[0].words.w1!=(uintptr_t)vtx||dl[0].words.w0!=dyn.words.w0||dyn.words.w1!=dl[0].words.w1)return 1;
    if(dl[1].words.w1!=(uintptr_t)&mat||dl[2].words.w1!=(uintptr_t)tex||
       dl[3].words.w1!=(uintptr_t)child||dl[4].words.w1!=0x06000010u||dl[5].words.w1!=0)return 2;
    if(cmds[0].actorEntryList.data!=actors||cmds[0].actorEntryList.length!=1)return 3;
    if(cmds[1].windSettings.x!=11||cmds[1].windSettings.y!=22||cmds[1].windSettings.z!=33||
       cmds[2].timeSettings.hour!=12||cmds[2].timeSettings.min!=34||cmds[2].timeSettings.timeSpeed!=5)return 4;
    if(cmds[3].skyboxSettings.skyboxId!=1||cmds[3].skyboxSettings.skyboxConfig!=2||
       cmds[3].skyboxSettings.envLightMode!=3||cmds[4].skyboxDisables.skyboxDisabled!=1)return 5;
    if(cmds[5].soundSettings.specId!=2||cmds[5].soundSettings.natureAmbienceId!=3||
       cmds[5].soundSettings.seqId!=4||cmds[6].echoSettings.echo!=7||
       cmds[7].specialFiles.keepObjectId!=0x1234||cmds[8].base.code!=SCENE_CMD_ID_END)return 6;
    if(OS_K0_TO_PHYSICAL(vtx)!=(uintptr_t)vtx)return 7;
    return 0;
}
