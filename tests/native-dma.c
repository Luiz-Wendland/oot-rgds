#include "dma.h"

typedef struct {void* romStart;void* romEnd;void* native;} VromMapEntry;
typedef struct {uintptr_t start,end;unsigned changed;} RgdsVromRange;
static u8 nativeData[]={0xa1,0xa2,0xa3,0xa4};
VromMapEntry gVromMap[]={{(void*)32,(void*)36,nativeData}};
unsigned int gVromMapCount=1;
const RgdsVromRange gRgdsVromRanges[]={{32,36,0}};
const RgdsVromRange gRgdsRetiredVrom[]={{64,68,1}};
const unsigned int gRgdsRetiredVromCount=1;
extern void PortDma_Init(const char*);
extern const void *PortRgds_MappedFileBase(uintptr_t,u32);
static unsigned invalidations;
void gfx_texture_cache_invalidate_range(const void* start,u32 size) {
    if(start&&size)invalidations++;
}
s32 osSendMesg(OSMesgQueue* q,OSMesg msg,s32 flag) {
    (void)flag;
    if(!q||q->validCount>=q->msgCount)return -1;
    q->msg[(q->first+q->validCount)%q->msgCount]=msg;
    q->validCount++;
    return 0;
}
#define CHECK(x,n) do{if(!(x))return n;}while(0)
int main(int argc,char**argv) {
    u8 out[8]={0};
    OSMesg storage;
    OSMesgQueue q={0};
    DmaRequest req={0};
    if(argc!=2)return 100;
    PortDma_Init(argv[1]); /* ROM-free synthetic byte file */
    _Static_assert(sizeof(req.size)==8,"LP64 request size");
    CHECK(PortRgds_MappedFileBase(32,4)==nativeData&&!PortRgds_MappedFileBase(32,3)&&
          !PortRgds_MappedFileBase(33,3)&&!PortRgds_MappedFileBase(64,4)&&
          !PortRgds_MappedFileBase((uintptr_t)-1,4),13);
    CHECK(DmaMgr_DmaRomToRam(32,out,4)==0&&out[0]==32&&out[3]==35,1);
    CHECK(DmaMgr_RequestSync(out,32,4)==0&&out[0]==0xa1&&out[3]==0xa4,2);
    CHECK(DmaMgr_DmaRomToRam(64,out,4)==0&&out[0]==64,3); /* retired VROM still raw */
    q.msg=&storage;q.msgCount=1;
    req.filename="fixture";req.line=17;
    CHECK(DmaMgr_RequestAsync(&req,out,32,4,9,&q,(OSMesg)(uintptr_t)0x1234)==0,4);
    CHECK(req.size==4&&req.vromAddr==32&&req.dramAddr==out&&req.unk_14==9,5);
    CHECK(req.notifyQueue==&q&&req.notifyMsg==storage&&req.line==17&&q.validCount==1,6);
    CHECK(out[0]==0xa1&&invalidations==4,7);
    CHECK(DmaMgr_RequestAsync(&req,out,8,4,0,&q,0)==-1&&out[0]==0xa1,8);
    CHECK(DmaMgr_RequestSync(out,32,((size_t)1<<32)+4)==-1&&out[0]==0xa1,9);
    CHECK(DmaMgr_DmaRomToRam(127,out,4)==-1&&out[0]==0xa1,10);
    CHECK(DmaMgr_DmaRomToRam((uintptr_t)-1,out,1)==-1&&out[0]==0xa1,11);
    CHECK(invalidations==4&&q.validCount==1,12);
    {
        OSIoMesg io={0};
        io.hdr.retQueue=&q;
        io.dramAddr=out;
        io.devAddr=8;
        io.size=4;
        CHECK(DmaMgr_AudioDmaHandler(NULL,&io,OS_READ)==-1&&out[0]==0xa1&&invalidations==4,14);
        q.validCount=0;
        CHECK(!DmaMgr_AudioDmaHandler(NULL,&io,OS_READ)&&out[0]==8&&out[3]==11,15);
        CHECK(invalidations==5&&q.validCount==1&&storage==NULL,16);
        CHECK(!DmaMgr_RequestSync(NULL,0,0)&&invalidations==5,17);
    }
    return 0;
}
