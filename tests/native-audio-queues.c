#include "audio.h"
#include "audiothread_cmd.h"
extern void AudioThread_ProcessSeqPlayerCmd(SequencePlayer*, AudioCmd*);
extern void AudioThread_ProcessChannelCmd(SequenceChannel*, AudioCmd*);
extern void AudioThread_QueueCmd(u32, void**);

AudioContext gAudioCtx;
extern OSMesgQueue sScriptLoadQueue;
extern s8* sScriptLoadDonePointers[16];
extern u32 func_800E5E20(u32*);
extern s32 func_800E5EDC(void);
extern void AudioLoad_ProcessScriptLoads(void);

/* The same native-width store used by the donor shim. */
s32 osRecvMesg(OSMesgQueue* q, OSMesg* msg, s32 flag) {
    (void)flag;
    if (!q || !q->validCount) return -1;
    if (msg) *msg = q->msg[q->first];
    q->first = (q->first + 1) % q->msgCount;
    q->validCount--;
    return 0;
}
static void put(OSMesgQueue* q, OSMesg* storage, u32 payload) {
    q->msg = storage;
    q->first = 0;
    q->msgCount = q->validCount = 1;
    *storage = (OSMesg)(uintptr_t)payload;
}
extern int check_audio_receive(int missing);
int main(int argc, char **argv) {
    int result=check_audio_receive(argc>1);
    (void)argv;
    if(result) return result;
    OSMesg msg;
    OSMesgQueue reset = {0};
    u32 out;
    s8 status = 7;
    _Static_assert(sizeof(OSMesg) == 8, "LP64 message");
    put(&gAudioCtx.externalLoadQueue, &msg, 0xFE123456u);
    if (func_800E5E20(&out) != 0xFE || out != 0x123456) return 1;
    if (func_800E5E20(&out) || out) return 2;
    gAudioCtx.audioResetQueueP = &reset;
    gAudioCtx.specId = 3;
    put(&reset, &msg, 3);
    if (func_800E5EDC() != 1) return 3;
    put(&reset, &msg, 4);
    if (func_800E5EDC() != -1 || func_800E5EDC() != 0) return 4;
    sScriptLoadDonePointers[5] = &status;
    put(&sScriptLoadQueue, &msg, 0x05000000u);
    AudioLoad_ProcessScriptLoads();
    if (status != 0 || sScriptLoadQueue.validCount != 0) return 5;
    /* Real donor queue producers and consumers, not reconstructed packing.
     * Distinct bytes catch opcode/argument reversal; dirty slot bytes catch
     * incomplete native-width writes. No ROM or soundfont is needed. */
    {
        SequencePlayer* player = &gAudioCtx.seqPlayers[0];
        static SequenceChannel channel;
        AudioCmd* cmd = gAudioCtx.threadCmdBuf;
        u8* p;
        unsigned i;
        void* pointer = (void*)&channel;
        for (i=0;i<sizeof(cmd[0]);i++) ((u8*)&cmd[0])[i]=0xA5;
        AUDIOCMD_GLOBAL_INIT_SEQPLAYER(2, 0x34, 0x12345678);
        if (cmd[0].op != AUDIOCMD_OP_GLOBAL_INIT_SEQPLAYER ||
            cmd[0].arg0 != 2 || cmd[0].arg1 != 0x34 || cmd[0].arg2 ||
            cmd[0].asUInt != 0x12345678u) return 6;
        p=(u8*)&cmd[0]+__builtin_offsetof(AudioCmd, asUInt);
        for (i=sizeof(u32);i<sizeof(void*);i++) if (p[i]) return 7;
        AUDIOCMD_SEQPLAYER_FADE_VOLUME_SCALE(0, 0.375f);
        AudioThread_ProcessSeqPlayerCmd(player, &cmd[1]);
        if (player->fadeVolumeScale != 0.375f || !player->recalculateVolume) return 8;
        AUDIOCMD_SEQPLAYER_SET_TRANSPOSITION(0, -7);
        AudioThread_ProcessSeqPlayerCmd(player, &cmd[2]);
        if (player->transposition != -7) return 9;
        AUDIOCMD_CHANNEL_SET_IO(0, 3, 2, -11);
        if (cmd[3].arg1 != 3 || cmd[3].arg2 != 2) return 10;
        AudioThread_ProcessChannelCmd(&channel, &cmd[3]);
        if (channel.seqScriptIO[2] != -11) return 11;
        AUDIOCMD_CHANNEL_SET_COMB_FILTER_GAIN(0, 3, 0xBEEF);
        AudioThread_ProcessChannelCmd(&channel, &cmd[4]);
        if (channel.combFilterGain != 0xBEEF) return 12;
        AUDIOCMD_SEQPLAYER_CHANGE_TEMPO_SEQTICKS(0, -1234);
        AudioThread_ProcessSeqPlayerCmd(player, &cmd[5]);
        if (player->tempoChange != (u16)-1234) return 13;
        AudioThread_QueueCmd(AUDIO_MK_CMD(0xE1, 0x12, 0x34, 0x56), &pointer);
        if (cmd[6].op != 0xE1 || cmd[6].arg0 != 0x12 ||
            cmd[6].arg1 != 0x34 || cmd[6].arg2 != 0x56 ||
            cmd[6].data != pointer || gAudioCtx.threadCmdWritePos != 7) return 14;
        /* Full queue keeps write index unchanged, including wrap. */
        gAudioCtx.threadCmdReadPos=0;
        gAudioCtx.threadCmdWritePos=255;
        AudioThread_QueueCmdS32(AUDIO_MK_CMD(0x82,1,2,3), 4);
        if (gAudioCtx.threadCmdWritePos != 255) return 15;
    }
    return 0;
}
