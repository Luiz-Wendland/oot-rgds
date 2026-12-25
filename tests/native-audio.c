#include "native_audio.h"
#include "font64_cache.h"
#include <string.h>

extern void exit(int) __attribute__((noreturn));
DmaHandler sDmaHandler;

AudioContext gAudioCtx;
static s32 dma_ok(OSPiHandle *, OSIoMesg *, s32);
static DmaHandler handler = dma_ok;
static int eq(const char *a, const char *b){ while(*a && *a==*b){a++;b++;} return *a==*b; }
static int dma_calls, send_calls, recv_calls, recv_result, send_result;
static OSMesg dma_msg;
static OSMesgQueue dma_queue;
static OSPiHandle cart;
static SampleDma dmas[4];
static u8 ram[4][0x80];
static const char *mode;

void PortRgds_AudioDmaFault(const char *op,uint32_t addr,uint32_t size,const char *why){ exit(9); }
void font64_fatal(unsigned id,const char *reason){ exit(8); }
uint32_t font64_cache_size(uint32_t n){ return n ? n + 0x100u : 0; }
s32 osSendMesg(OSMesgQueue *q, OSMesg m, s32 flag){ send_calls++; return send_result; }
s32 osRecvMesg(OSMesgQueue *q, OSMesg *m, s32 flag){ recv_calls++; return recv_result; }
void osCreateMesgQueue(OSMesgQueue *q, OSMesg *m, s32 n){ q->msg=m; q->msgCount=n; q->validCount=0; }
void Audio_InvalDCache(void *b, s32 n){}
static s32 dma_ok(OSPiHandle *h, OSIoMesg *mb, s32 d){
    dma_calls++;
    if (h!=&cart || mb->dramAddr==0 || mb->size==0) __builtin_trap();
    return 0;
}
static s32 dma_reject(OSPiHandle *h, OSIoMesg *mb, s32 d){ dma_calls++; return -1; }

static void reset(void) {
    memset(&gAudioCtx, 0, sizeof gAudioCtx);
    memset(dmas, 0, sizeof dmas);
    gAudioCtx.sampleDmas = dmas;
    gAudioCtx.sampleDmaCount = 4;
    gAudioCtx.sampleDmaListSize1 = 2;
    for (unsigned i = 0; i < 4; ++i) {
        dmas[i].ramAddr = ram[i];
        dmas[i].size = 0x40;
        dmas[i].sizeUnused = 0x40;
        dmas[i].devAddr = 0x1000u * (i + 1);
        dmas[i].ttl = 1;
    }
    gAudioCtx.sampleDmaReuseQueue1[0] = 1;
    gAudioCtx.sampleDmaReuseQueue1WrPos = 1;
    gAudioCtx.cartHandle = &cart;
    gAudioCtx.curAudioFrameDmaQueue.msg = &dma_msg;
    gAudioCtx.curAudioFrameDmaQueue.msgCount = 1;
    gAudioCtx.syncDmaQueue.msg = &dma_msg;
    gAudioCtx.syncDmaQueue.msgCount = 1;
    handler = dma_ok; sDmaHandler = handler;
    dma_calls = send_calls = recv_calls = 0;
    recv_result = 0; send_result = 0;
}

int main(int argc, char **argv) {
    u8 ref;
    void *p;
    SampleDma saved;
    reset();
    if (argc > 1) {
        mode = argv[1];
        if (eq(mode, "short-index")) {
            gAudioCtx.sampleDmaReuseQueue1[0] = 2;
            ref = 0;
            rgds_audio_dma_sample_data(0x2800, 0x20, 0, &ref, MEDIUM_CART);
        } else if (eq(mode, "long-index")) {
            gAudioCtx.sampleDmaReuseQueue2[0] = 1;
            gAudioCtx.sampleDmaReuseQueue2WrPos = 1;
            ref = 0;
            rgds_audio_dma_sample_data(0x3800, 0x20, 1, &ref, MEDIUM_CART);
        } else if (eq(mode, "dma-bad")) {
            saved = dmas[1]; dmas[1].sizeUnused = 0;
            gAudioCtx.sampleDmaReuseQueue1[0] = 1;
            ref = 0;
            gAudioCtx.curAudioFrameDmaQueue.validCount = 1;
            rgds_audio_dma_sample_data(0x2800, 0x20, 0, &ref, MEDIUM_CART);
        } else if (eq(mode, "dma-overflow")) {
            dmas[1].size = 0xffff;
            gAudioCtx.sampleDmaReuseQueue1[0] = 1;
            ref = 0;
            rgds_audio_dma_sample_data(0xfffff800, 0x20, 0, &ref, MEDIUM_CART);
        } else if (eq(mode, "dma-rejected")) {
            handler = dma_reject; sDmaHandler = handler;
            gAudioCtx.sampleDmaReuseQueue1[0] = 1;
            dmas[1].sizeUnused = 0;
            ref = 0;
            rgds_audio_dma_sample_data(0x2800, 0x20, 0, &ref, MEDIUM_CART);
        } else if (eq(mode, "sync-missing")) {
            recv_result = -1;
            rgds_audio_sync_dma(0x100, ram[0], 0x400, MEDIUM_CART);
        } else if (eq(mode, "async-full")) {
            send_result = -1;
            rgds_audio_async_fail(&dma_queue);
        } else if (eq(mode, "table-header")) {
            rgds_audio_table_init(NULL, 0, 0);
        } else if (eq(mode, "table-rebase")) {
            union { AudioTable t; struct { AudioTableHeader header; AudioTableEntry e[1]; } storage; } tbl;
            memset(&tbl, 0, sizeof tbl);
            tbl.t.header.numEntries = 1;
            tbl.storage.e[0].size = 0x10; tbl.storage.e[0].medium = MEDIUM_CART;
            rgds_audio_table_init(&tbl.t, 0x2000, 1);
            rgds_audio_table_init(&tbl.t, 0x3000, 1);
        } else if (eq(mode, "table-alias")) {
            union { AudioTable t; struct { AudioTableHeader header; AudioTableEntry e[2]; } storage; } tbl;
            memset(&tbl, 0, sizeof tbl);
            tbl.t.header.numEntries = 2;
            tbl.storage.e[0].size = 0;
            tbl.storage.e[0].romAddr = 2; /* outside the two-entry table */
            tbl.storage.e[1].size = 0x10; tbl.storage.e[1].medium = MEDIUM_CART;
            rgds_audio_table_init(&tbl.t, 0x2000, 1);
        } else if (eq(mode, "table-overflow")) {
            union { AudioTable t; struct { AudioTableHeader header; AudioTableEntry e[1]; } storage; } tbl;
            memset(&tbl, 0, sizeof tbl);
            tbl.t.header.numEntries = 1;
            tbl.storage.e[0].size = 0x2000; tbl.storage.e[0].romAddr = 0xffffff00; tbl.storage.e[0].medium = MEDIUM_CART;
            rgds_audio_table_init(&tbl.t, 0x2000, 1);
        } else if (eq(mode, "alloc-zero")) {
            rgds_audio_alloc_size(FONT_TABLE, 3, 0);
        } else {
            return 20;
        }
        return 10; /* expected fault did not happen */
    }

    if (rgds_audio_dma_sample_data(0x1000, 0, 0, &ref, MEDIUM_CART) != NULL) return 1;
    ref = 0;
    if (rgds_audio_dma_sample_data(0x1010, 0x20, 0, &ref, MEDIUM_CART) != ram[0] + 0x10) return 2;
    if (dmas[0].ttl != 2 || dma_calls) return 3;
    gAudioCtx.sampleDmaListSize1 = 0;
    gAudioCtx.sampleDmaReuseQueue1WrPos = 0;
    ref = 0;
    if (rgds_audio_dma_sample_data(0x9000, 0x20, 0, &ref, MEDIUM_CART) != NULL || dma_calls) return 4;
    reset();
    gAudioCtx.sampleDmas[2].sizeUnused = 0;
    gAudioCtx.sampleDmaReuseQueue1WrPos = 0;
    ref = 0;
    p = rgds_audio_dma_sample_data(0x3000, 0x20, 0, &ref, MEDIUM_CART);
    if (p != NULL || dma_calls) return 5; /* stale slot is not live and queue1 is empty */
    reset();
    ref = 7;
    if (rgds_audio_dma_sample_data(0x2800, 0x20, 0, &ref, MEDIUM_CART) != ram[1]) return 6;
    if (ref != 1 || dmas[1].devAddr != 0x2800 || dmas[1].sizeUnused != 0x40 ||
        gAudioCtx.curAudioFrameDmaCount != 1 || dma_calls != 1 ||
        gAudioCtx.sampleDmaReuseQueue1RdPos != 1 || dmas[1].ttl != 3) return 7;
    gAudioCtx.curAudioFrameDmaCount = 64;
    ref = 0;
    p = rgds_audio_dma_sample_data(0x5000, 0x20, 0, &ref, MEDIUM_CART);
    if (p != NULL) return 81;
    if (dma_calls != 1) return 82;
    gAudioCtx.curAudioFrameDmaCount = 0;
    ref = 0;
    if (rgds_audio_dma_sample_data(0x5004, 0x40, 0, &ref, MEDIUM_CART) != NULL || dma_calls != 1) return 9;
    reset();
    ref = 0;
    if (rgds_audio_dma_sample_data(0x3000, 0x20, 1, &ref, MEDIUM_CART) != ram[2] || ref != 2 ||
        dma_calls || dmas[2].ttl != 32) return 10;
    reset();
    gAudioCtx.sampleDmaReuseQueue2[0] = 3;
    gAudioCtx.sampleDmaReuseQueue2WrPos = 1;
    dmas[3].sizeUnused = 0;
    ref = 0;
    if (rgds_audio_dma_sample_data(0x3800, 0x20, 1, &ref, MEDIUM_CART) != ram[3] || ref != 3 ||
        gAudioCtx.curAudioFrameDmaCount != 1 || dma_calls != 1 ||
        gAudioCtx.sampleDmaReuseQueue2RdPos != 1) return 11;

    reset();
    {
        union { AudioTable t; struct { AudioTableHeader header; AudioTableEntry e[4]; } storage; } tbl;
        memset(&tbl, 0, sizeof tbl);
        tbl.t.header.numEntries = 4;
        tbl.storage.e[0].size = 0x100; tbl.storage.e[0].medium = MEDIUM_CART; tbl.storage.e[0].romAddr = 0x10;
        tbl.storage.e[1].size = 0; tbl.storage.e[1].romAddr = 0;
        tbl.storage.e[2].size = 0x20; tbl.storage.e[2].medium = MEDIUM_UNK; tbl.storage.e[2].romAddr = 0xffffff00;
        tbl.storage.e[3].size = 0; tbl.storage.e[3].romAddr = 2;
        rgds_audio_table_init(&tbl.t, 0x2000, 7);
        if (tbl.t.header.romAddr != 0x2000 || tbl.t.header.unkMediumParam != 7 ||
            tbl.storage.e[0].romAddr != 0x2010 || tbl.storage.e[2].romAddr != 0xffffff00u) return 12;
        tbl.storage.e[0].size = 0x200;
        rgds_audio_table_init(&tbl.t, 0x2000, 9);
        if (tbl.t.header.romAddr != 0x2000 || tbl.t.header.unkMediumParam != 9 ||
            tbl.storage.e[0].size != 0x200 || tbl.storage.e[0].romAddr != 0x2010) return 13;
    }
    if (rgds_audio_alloc_size(FONT_TABLE, 0, 0x40) != 0x140) return 14;
    if (rgds_audio_alloc_size(SEQUENCE_TABLE, 0, 0x40) != 0x40) return 15;
    gAudioCtx.syncDmaQueue.validCount = 0;
    rgds_audio_sync_dma(0x100, ram[0], 0x500, MEDIUM_CART);
    if (dma_calls != 2 || recv_calls != 2) return 16;
    rgds_audio_async_fail(&dma_queue);
    if (send_calls != 1) return 17;
    {
        AudioCmd cmd;
        u8 wr, rd;
        u32 op = 0x12345678u, scalar = 0xdeadbeefu, raw = __builtin_bswap32(op);
        static int target;
        void *ptr = &target;
        void **pp = &ptr;
        u32 out;
        memset(&cmd, 0, sizeof cmd);
        wr = 4; rd = 8;
        rgds_audio_queue_cmd(&cmd, &wr, &rd, op, &scalar, 1);
        if (wr != 5 || cmd.opArgs != raw || cmd.asUInt != scalar) return 20;
        memset(&cmd, 0, sizeof cmd);
        wr = 4; rd = 8;
        rgds_audio_queue_cmd(&cmd, &wr, &rd, op, pp, 0);
        if (wr != 5 || cmd.opArgs != raw || cmd.data != &target) return 21;
        wr = 4; rd = 5;
        rgds_audio_queue_cmd(&cmd, &wr, &rd, op, &scalar, 1);
        if (wr != 4) return 22;
        wr = 255; rd = 0;
        rgds_audio_queue_cmd(&cmd, &wr, &rd, op, &scalar, 1);
        if (wr != 255) return 26; /* full wrap is rejected as well */
        out = 0xffffffffu;
        if (rgds_audio_load_message((OSMesg)(uintptr_t)0x005a123456u, &out) != 0x5a ||
            out != 0x123456u) return 23;
        if (rgds_audio_reset_message((OSMesg)(uintptr_t)7u, 7) != 1) return 24;
        if (rgds_audio_reset_message((OSMesg)(uintptr_t)7u, 8) != -1) return 25;
    }
    return 0;
}
