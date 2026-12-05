#include "audio.h"

AudioContext gAudioCtx;
static OSPiHandle cart;
static OSMesg syncMsg;
static SampleDma dmas[2];
static u8 data[2][64] __attribute__((aligned(16)));
static int mode, calls;

extern void AudioLoad_SyncDma(u32 devAddr, u8* ramAddr, u32 size, s32 medium);
extern void* AudioLoad_DmaSampleData(u32 devAddr, u32 size, s32 arg2, u8* index, s32 medium);

s32 osSendMesg(OSMesgQueue* q, OSMesg msg, s32 flag) {
    (void)flag;
    if (!q || q->validCount >= q->msgCount) return -1;
    q->msg[(q->first+q->validCount)%q->msgCount]=msg;
    q->validCount++;
    return 0;
}
s32 osRecvMesg(OSMesgQueue* q, OSMesg* msg, s32 flag) {
    (void)flag;
    if (!q || !q->validCount) return -1;
    if (msg) *msg=q->msg[q->first];
    q->first=(q->first+1)%q->msgCount;
    q->validCount--;
    return 0;
}
void Audio_InvalDCache(void* p,s32 size) {(void)p;(void)size;}
s32 osEPiStartDma(OSPiHandle* h,OSIoMesg* m,s32 direction) {
    u32 i;
    (void)h;
    calls++;
    if (mode==1 || direction!=OS_READ) return -1;
    if (mode==2) return 0;
    for(i=0;i<m->size;i++)((u8*)m->dramAddr)[i]=(u8)(m->devAddr+i);
    return osSendMesg(m->hdr.retQueue,NULL,OS_MESG_NOBLOCK);
}
#define CHECK(x,n) do {if(!(x))return n;}while(0)
int main(int argc,char**argv) {
    u8 idx=255;
    void* p;
    gAudioCtx.cartHandle=&cart;
    gAudioCtx.syncDmaQueue.msg=&syncMsg;
    gAudioCtx.syncDmaQueue.msgCount=1;
    if(argc>1) {
        if(argv[1][0]=='r')mode=1;
        else if(argv[1][0]=='m')mode=2;
        else gAudioCtx.syncDmaQueue.validCount=1;
        AudioLoad_SyncDma(0x1000,data[0],16,MEDIUM_CART);
        return 0; /* should not reach */
    }
    AudioLoad_SyncDma(0x1000,data[0],16,MEDIUM_CART);
    CHECK(calls==1&&data[0][15]==15&&!gAudioCtx.syncDmaQueue.validCount,1);
    gAudioCtx.curAudioFrameDmaQueue.msg=gAudioCtx.curAudioFrameDmaMsgBuf;
    gAudioCtx.curAudioFrameDmaQueue.msgCount=64;
    gAudioCtx.sampleDmas=dmas;
    gAudioCtx.sampleDmaCount=2;gAudioCtx.sampleDmaListSize1=1;
    dmas[0].ramAddr=data[0];dmas[1].ramAddr=data[1];
    dmas[0].size=dmas[1].size=64;
    gAudioCtx.sampleDmaReuseQueue1[0]=0;
    gAudioCtx.sampleDmaReuseQueue1WrPos=1;
    p=AudioLoad_DmaSampleData(0x2003,32,0,&idx,MEDIUM_CART);
    CHECK(p==data[0]+3&&idx==0&&data[0][3]==3,2);
    CHECK(calls==2&&gAudioCtx.curAudioFrameDmaCount==1&&gAudioCtx.curAudioFrameDmaQueue.validCount==1,3);
    gAudioCtx.curAudioFrameDmaCount=64;
    /* A cache hit is valid even at descriptor saturation. */
    CHECK(AudioLoad_DmaSampleData(0x2003,32,0,&idx,MEDIUM_CART)==p&&calls==2,4);
    gAudioCtx.sampleDmaReuseQueue1[1]=0;gAudioCtx.sampleDmaReuseQueue1WrPos=2;
    CHECK(!AudioLoad_DmaSampleData(0x3003,32,0,&idx,MEDIUM_CART),5);
    CHECK(gAudioCtx.sampleDmaReuseQueue1RdPos==1&&calls==2,6);
    gAudioCtx.curAudioFrameDmaCount=0;
    gAudioCtx.curAudioFrameDmaQueue.validCount=0;
    /* Both an oversized hit and an oversized fresh transfer are rejected
       without wrapping the unsigned cache-size check or consuming a slot. */
    CHECK(!AudioLoad_DmaSampleData(0x2003,65,0,&idx,MEDIUM_CART),7);
    CHECK(!AudioLoad_DmaSampleData(0x300f,64,0,&idx,MEDIUM_CART),8);
    CHECK(gAudioCtx.sampleDmaReuseQueue1RdPos==1&&calls==2,9);

    /* An unused slot has devAddr=0, sizeUnused=0, but a nonzero capacity.
       It must not satisfy a request without doing PI DMA, for either pool. */
    dmas[0].devAddr=dmas[1].devAddr=0;
    dmas[0].sizeUnused=dmas[1].sizeUnused=0;
    dmas[0].ttl=dmas[1].ttl=0;
    dmas[0].reuseIndex=dmas[1].reuseIndex=0;
    gAudioCtx.sampleDmaReuseQueue1RdPos=0;
    gAudioCtx.sampleDmaReuseQueue1WrPos=1;
    gAudioCtx.sampleDmaReuseQueue1[0]=0;
    gAudioCtx.sampleDmaReuseQueue2RdPos=0;
    gAudioCtx.sampleDmaReuseQueue2WrPos=1;
    gAudioCtx.sampleDmaReuseQueue2[0]=1;
    idx=0;
    p=AudioLoad_DmaSampleData(0x0003,16,0,&idx,MEDIUM_CART);
    CHECK(p==data[0]+3&&calls==3&&dmas[0].sizeUnused==64,10);
    CHECK(AudioLoad_DmaSampleData(0x0003,16,0,&idx,MEDIUM_CART)==p&&calls==3,11);
    idx=255;
    p=AudioLoad_DmaSampleData(0x0003,16,1,&idx,MEDIUM_CART);
    CHECK(p==data[1]+3&&idx==1&&calls==4&&dmas[1].sizeUnused==64,12);
    CHECK(AudioLoad_DmaSampleData(0x0003,16,1,&idx,MEDIUM_CART)==p&&calls==4,13);
    return 0;
}
