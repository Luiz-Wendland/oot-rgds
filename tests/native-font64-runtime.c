#include "audio.h"
#include "font64_cache.h"

typedef struct {
    s32 sampleBankId1, sampleBankId2, baseAddr1, baseAddr2;
    u32 medium1, medium2;
} SampleBankRelocInfo;
extern void AudioLoad_RelocateFont(s32 id, void* raw, SampleBankRelocInfo* banks);
extern void AudioLoad_InitTable(AudioTable* table,u32 base,u16 param);
extern void PortRgds_AudioForgetFont(s32 id);
extern void PortRgds_AudioForgetTransientFonts(void);

AudioContext gAudioCtx;
static AudioTable fonts = { {1,0,0,{0}}, {{256,256,MEDIUM_CART,0,0,0,0}} };
static AudioTable banks = { {1,0,0,{0}}, {{0x100000,256,MEDIUM_CART,0,0,0,0}} };
static RgdsAudioTable aliasTable = { {2,0,0,{0}}, {{16,32,MEDIUM_CART,0,0,0,0},{0,0,MEDIUM_CART,0,0,0,0}} };
static SoundFont font;
static u8 cache[256*FONT64_CACHE_SCALE] __attribute__((aligned(16)));
static OSMesg msg;
static void put(u8* p,u32 n) {
    p[0]=n>>24;p[1]=n>>16;p[2]=n>>8;p[3]=n;
}
s32 osSendMesg(OSMesgQueue* q, OSMesg payload, s32 flag) {
    (void)flag;
    if (!q || q->validCount>=q->msgCount) return -1;
    q->msg[(q->first+q->validCount)%q->msgCount]=payload;
    q->validCount++;
    return 0;
}
#define CHECK(x,n) do {if(!(x))return n;}while(0)
int main(void) {
    SampleBankRelocInfo reloc={0,0xFF,0x100000,0,MEDIUM_CART,0};
    Sample* sample;
    AudioPreloadReq* preload;
    AudioAsyncLoad* job;
    unsigned i;
    AudioLoad_InitTable((AudioTable*)&aliasTable,0x100000,0);
    CHECK(aliasTable.entries[0].romAddr==0x100010&&aliasTable.entries[1].romAddr==0,13);
    AudioLoad_InitTable((AudioTable*)&aliasTable,0x100000,0);
    CHECK(aliasTable.entries[0].romAddr==0x100010&&aliasTable.entries[1].romAddr==0,14);
    gAudioCtx.soundFontTable=&fonts;
    gAudioCtx.sampleBankTable=&banks;
    gAudioCtx.soundFontList=&font;
    gAudioCtx.fontLoadStatus[0]=LOAD_STATUS_COMPLETE;
    font.numInstruments=1;
    font.sampleBankId1=0;font.sampleBankId2=0xFF;
    put(cache+8,64);cache[66]=127;
    put(cache+68,160);put(cache+80,144);put(cache+84,0x3f800000);
    put(cache+144,0x02000009);put(cache+148,8);
    put(cache+152,176);put(cache+156,192);
    put(cache+160,0x000303e8);put(cache+164,0xffff0000);
    put(cache+176,1);put(cache+180,100);
    put(cache+192,2);put(cache+196,1);
    AudioLoad_RelocateFont(0,cache,&reloc);
    sample=font.instruments[0]->normalPitchTunedSample.sample;
    CHECK(sample&&sample->size==9&&sample->codec==CODEC_ADPCM&&sample->medium==MEDIUM_CART,1);
    CHECK(sample->isRelocated&&sample->unk_bit26&&sample->sampleAddr==(void*)(uintptr_t)0x100008,2);
    CHECK(sample->loop->header.start==1&&sample->book->header.order==2,3);
    CHECK(font.instruments[0]->envelope[0].delay==3&&font.instruments[0]->envelope[0].arg==1000,4);
    CHECK(gAudioCtx.numUsedSamples==1&&gAudioCtx.usedSamples[0]==sample,5);
    /* The wire bytes are still intact; graph lives entirely in reserved tail. */
    CHECK(cache[144]==2&&cache[147]==9&&(uintptr_t)sample>=(uintptr_t)cache+256,6);
    for(i=0;i<2;i++) {
        gAudioCtx.preloadSampleStack[i].sample=sample;
        gAudioCtx.preloadSampleStack[i].encodedInfo=(i<<24)|0xFFFFFF;
        gAudioCtx.preloadSampleStack[i].isFree=false;
    }
    gAudioCtx.preloadSampleStackTop=2;
    preload=&gAudioCtx.preloadSampleStack[0];
    job=&gAudioCtx.asyncLoads[0];
    job->status=1;
    job->retQueue=&gAudioCtx.preloadSampleQueue;
    job->retMsg=preload->encodedInfo;
    gAudioCtx.preloadSampleQueue.msg=&msg;
    gAudioCtx.preloadSampleQueue.msgCount=1;
    /* Permanent cache survives a session reset. */
    gAudioCtx.fontLoadStatus[0]=LOAD_STATUS_PERMANENTLY_LOADED;
    PortRgds_AudioForgetTransientFonts();
    CHECK(font.instruments&&job->status&&!preload->isFree,7);
    gAudioCtx.fontLoadStatus[0]=LOAD_STATUS_COMPLETE;
    PortRgds_AudioForgetFont(0);
    CHECK(!font.instruments&&!font.drums&&!font.soundEffects,8);
    CHECK(preload->isFree&&gAudioCtx.preloadSampleStack[1].isFree&&!job->status,9);
    CHECK(gAudioCtx.preloadSampleQueue.validCount==1&&(u32)(uintptr_t)msg==0xFFFFFF,10);
    PortRgds_AudioForgetFont(0);
    CHECK(gAudioCtx.preloadSampleQueue.validCount==1,11);
    gAudioCtx.numUsedSamples=0;
    reloc.baseAddr1=0x200000;
    AudioLoad_RelocateFont(0,cache,&reloc);
    CHECK(font.instruments[0]->normalPitchTunedSample.sample->sampleAddr==(void*)(uintptr_t)0x200008,12);
    return 0;
}
