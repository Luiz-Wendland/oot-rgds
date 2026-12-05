#include "cutscene.h"
#include "memory_utils.h"
extern void Cutscene_EnsureNormalized(void*);
extern void Cutscene_ForgetNormalizedRange(void*,void*);
extern u32 gCsSceneLoadGeneration;
extern u8 D_80121210,D_80121211,D_80121212;
extern void func_800AD410(void);
extern void func_800AD488(void);
void* MemCpy(void* dst,const void* src,s32 n) {
    u8 *d=dst;const u8 *s=src;
    while(n-- > 0)*d++=*s++;
    return dst;
}
/* Real packed-word script, no ROM content. */
static u32 script[]={1,50,CS_CMD_TEXT,1,0x12340005,0x00200000,0x56789abc,0xffffffff};
static void reset(u32* s) {
    s[0]=1;s[1]=50;s[2]=CS_CMD_TEXT;s[3]=1;
    s[4]=0x12340005;s[5]=0x00200000;s[6]=0x56789abc;s[7]=0xffffffff;
}
static int valid(u32* s) {
    CsCmdText *v=(CsCmdText*)(s+4);
    return v->textId==0x1234&&v->startFrame==5&&v->endFrame==32&&s[6]==0x9abc5678;
}
int main(void) {
    u32 loaded[8];
    _Static_assert(sizeof(CsCmdText)==12&&sizeof(CutsceneCameraPoint)==16&&sizeof(CsCmdActorCue)==48,"wire ABI");
    Cutscene_EnsureNormalized(script);
    if(!valid(script))return 1;
    Cutscene_EnsureNormalized(script);
    if(!valid(script))return 2;
    reset(script);
    Cutscene_ForgetNormalizedRange(script,script+8);
    Cutscene_EnsureNormalized(script);
    if(!valid(script))return 3;
    reset(loaded);Cutscene_EnsureNormalized(loaded);
    if(!valid(loaded))return 4;
    Cutscene_EnsureNormalized(loaded);
    if(!valid(loaded))return 5;
    reset(loaded);gCsSceneLoadGeneration++;
    Cutscene_EnsureNormalized(loaded);
    if(!valid(loaded))return 6;
    D_80121210=0;D_80121211=1;D_80121212=0;
    func_800AD410();
    if(!D_80121210||D_80121211)return 7;
    func_800AD488();
    if(D_80121210)return 8;
    return 0;
}
