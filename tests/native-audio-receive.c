/* Compile with the same forced includes as the restored audio thread. */
#include "audio.h"

int check_audio_receive(int missing) {
    OSMesgQueue *queue=&gAudioCtx.curAudioFrameDmaQueue;
    OSMesg input=(OSMesg)(uintptr_t)0x12345678fedcba98ULL;
    OSMesg output=NULL;
    union { u64 align; struct { u32 word, guard; } slot; } dst;
    dst.slot.word=0;
    dst.slot.guard=0xdecafbad;
    if (missing) {
        gAudioCtx.curAudioFrameDmaCount=3;
        queue->msg=&input;
        queue->first=0;
        queue->msgCount=queue->validCount=1;
        if (osRecvMesg(queue,NULL,OS_MESG_NOBLOCK)) return 25;
        osRecvMesg(queue,NULL,OS_MESG_BLOCK);
        return 20;
    }
    if (osRecvMesg(queue,NULL,OS_MESG_NOBLOCK)!=-1) return 21;
    queue->msg=&input;
    queue->first=0;
    queue->msgCount=queue->validCount=1;
    if (osRecvMesg(queue,&output,OS_MESG_NOBLOCK) || output!=input) return 22;
    queue->validCount=1;
    if (osRecvMesg(queue,(OSMesg*)&dst.slot.word,OS_MESG_NOBLOCK) ||
        dst.slot.word!=0xfedcba98u || dst.slot.guard!=0xdecafbad) return 23;
    if (osRecvMesg(queue,&output,OS_MESG_NOBLOCK)!=-1 || output!=input) return 24;
    return 0;
}
