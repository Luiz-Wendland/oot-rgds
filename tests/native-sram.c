#include "sram.h"
#include "../port/native_save_session.h"
#include "file_select_state.h"
#include "scene.h"
#include "play_state.h"
#include "ss_sram.h"
#include "save.h"
#include "ultra64.h"
#include "memory_utils.h"
SaveContext gSaveContext;
static u8 buffer[SRAM_SIZE] __attribute__((aligned(8)));
static FileSelectState fileSelect;
static const u8 name[8]={0xAB,0xAC,0xAD,0xAE,0xDF,0xDF,0xDF,0xDF};
static int slot_ok(unsigned slot,int occupied){
    Save saved;
    u16 sum=0,expected;
    unsigned i;
    MemCpy(&saved,buffer+gSramSlotOffsets[slot],sizeof saved);
    expected=saved.info.checksum.value;saved.info.checksum.value=0;
    for(i=0;i<sizeof(Save)/2;i++)sum+=((u16*)&saved)[i];
    if(sum!=expected)return 0;
    if(occupied){
        const char magic[6]={'Z','E','L','D','A','Z'};
        for(i=0;i<6;i++)if(saved.info.playerData.newf[i]!=magic[i])return 0;
        for(i=0;i<8;i++)if(saved.info.playerData.playerName[i]!=name[i])return 0;
        return saved.linkAge==LINK_AGE_CHILD&&saved.entranceIndex==ENTR_LINKS_HOUSE_0;
    }
    return saved.info.playerData.newf[0]==0;
}
static s8 mode=-1;
void Audio_SetSoundOutputMode(s8 value){mode=value;}
void* MemCpy(void* dst,const void* src,s32 n){
    u8* d=dst;const u8* s=src;while(n-->0)*d++=*s++;return dst;
}
void PortDbgX(const char* s,unsigned v){(void)s;(void)v;}
u64 PortRgds_MonotonicNs(void){return 0;}
extern void PortSram_FlushNow(void);
extern int PortRgds_AutosaveSerialize(PlayState* play, u8 expectedFileNum);
typedef struct {void* romStart;void* romEnd;void* native;} VromMapEntry;
typedef struct {uintptr_t start,end;unsigned changed;} RgdsVromRange;
VromMapEntry gVromMap[1];
unsigned int gVromMapCount=0;
const RgdsVromRange gRgdsVromRanges[1]={{0,0,0}},gRgdsRetiredVrom[1]={{0,0,0}};
const unsigned int gRgdsRetiredVromCount=0;
void gfx_texture_cache_invalidate_range(const void* p,u32 n){(void)p;(void)n;}
int main(int argc,char**argv){
    SramContext ctx={buffer};
    const u8 magic[]={0x98,0x09,0x10,0x21,'Z','E','L','D','A'};
    _Static_assert(sizeof(Save)==0x1354&&sizeof(SaveContext)==0x1428,"retail save ABI");
    if(argc!=2||SRAM_DEVICE_ADDR!=0x08000000u)return 1;
    /* Same call as ConsoleLogo_Destroy. In the unpatched native TU,
       OS_K1_TO_PHYSICAL(0xA8000000) traps before the first DMA. */
    Sram_InitSram(NULL,&ctx);
    for(unsigned i=0;i<sizeof magic;i++)if(buffer[3+i]!=magic[i])return 2;
    if(argv[1][0]=='w'){
        if(mode!=0||buffer[0x123]!=0xff)return 3;
        buffer[0]=1;Sram_WriteSramHeader(&ctx);
        u8 v=0x7b;SsSram_ReadWrite(SRAM_DEVICE_ADDR+0x123,&v,1,OS_WRITE);
        PortSram_FlushNow();
    }else if(argv[1][0]=='r'){
        if(mode!=1||buffer[0x123]!=0x7b||gSaveContext.soundSetting!=1)return 4;
    }else if(argv[1][0]=='c'){
        PlayState play={0};
        /* Actual file-select initialization, new-file creation and copy. */
        Sram_VerifyAndLoadAllSaves(&fileSelect,&ctx);
        if(!slot_ok(0,0)||!slot_ok(3,0))return 5;
        fileSelect.buttonIndex=1;gSaveContext.fileNum=1;
        MemCpy(fileSelect.fileNames[1],name,sizeof name);
        Sram_InitSave(&fileSelect,&ctx);
        if(!slot_ok(1,1)||!slot_ok(4,1))return 6;
        /* Preserve the old slot's padding, which is not SaveContext data. */
        u8 sentinel=0xA5;
        SsSram_ReadWrite(SRAM_DEVICE_ADDR+gSramSlotOffsets[1]+sizeof(SaveContext),&sentinel,1,OS_WRITE);
        Sram_WriteSave(&ctx);
        u8 padding=0;
        SsSram_ReadWrite(SRAM_DEVICE_ADDR+gSramSlotOffsets[1]+sizeof(SaveContext),&padding,1,OS_READ);
        if(padding!=sentinel)return 7;
        play.sceneId=SCENE_LINKS_HOUSE;
        gSaveContext.save.info.playerData.rupees=77;
        if(!PortRgds_AutosaveSerialize(&play,1))return 14;
        if(gSaveContext.save.info.playerData.savedSceneId!=SCENE_LINKS_HOUSE||
           !slot_ok(1,1)||!slot_ok(4,1)||!slot_ok(0,0)||!slot_ok(3,0))return 15;
        /* Reload the actual DMA-backed bytes, not the file-select cache. */
        SsSram_ReadWrite(SRAM_DEVICE_ADDR,buffer,SRAM_SIZE,OS_READ);
        Save serialized;
        MemCpy(&serialized,buffer+gSramSlotOffsets[1],sizeof serialized);
        if(serialized.info.playerData.rupees!=77||
           serialized.info.playerData.savedSceneId!=SCENE_LINKS_HOUSE||
           serialized.info.sceneFlags[SCENE_LINKS_HOUSE].chest!=0x12345678u)return 16;
        fileSelect.selectedFileIndex=1;fileSelect.copyDestFileIndex=2;
        Sram_CopySave(&fileSelect,&ctx);
        if(!slot_ok(2,1)||!slot_ok(5,1))return 8;
        /* Corrupt the primary only, then let the real verifier repair it. */
        u8 bad=0;
        SsSram_ReadWrite(SRAM_DEVICE_ADDR+gSramSlotOffsets[1]+offsetof(Save,info.playerData.newf),&bad,1,OS_WRITE);
        Sram_VerifyAndLoadAllSaves(&fileSelect,&ctx);
        if(!slot_ok(1,1)||!slot_ok(4,1))return 9;
        Sram_VerifyAndLoadAllSaves(&fileSelect,&ctx);
        if(!slot_ok(1,1)||!slot_ok(4,1))return 10;
        fileSelect.selectedFileIndex=2;Sram_EraseSave(&fileSelect,&ctx);
        if(!slot_ok(2,0)||!slot_ok(5,0))return 11;
        /* A later file-select operation may write the whole cache back.
         * Both erased records must already match the PI-backed image. */
        for(unsigned slot=2;slot<=5;slot+=3){
            u16 off=gSramSlotOffsets[slot];
            SsSram_ReadWrite(SRAM_DEVICE_ADDR+off,&serialized,sizeof serialized,OS_READ);
            for(unsigned j=0;j<sizeof serialized;j++)
                if(buffer[off+j]!=((u8*)&serialized)[j])return 17;
        }
        PortSram_FlushNow();
    }else if(argv[1][0]=='v'){
        /* New process: the real verifier must preserve the created name,
         * initial house entrance and erased slot after disk reload. */
        Sram_VerifyAndLoadAllSaves(&fileSelect,&ctx);
        if(!slot_ok(1,1)||!slot_ok(4,1)||!slot_ok(2,0)||!slot_ok(5,0))return 12;
        PortSram_FlushNow();
    }else return 13;
    return 0;
}

void Play_SaveSceneFlags(PlayState* play){
    gSaveContext.save.info.sceneFlags[play->sceneId].chest=0x12345678u;
}
