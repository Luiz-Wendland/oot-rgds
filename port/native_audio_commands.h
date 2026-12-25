#ifndef RGDS_AUDIO_COMMANDS_H
#define RGDS_AUDIO_COMMANDS_H
#include "ultra64/abi.h"
/* Bind the packet first: synthesis frequently passes cmd++. Reject high
 * addresses before narrowing, including sample bases used by synthesis. */
#define RGDS_AUDIO_ADDRESS(x) RGDS_PHYSICAL(x)
#define RGDS_ACMD(pkt,op,params,addr) do { \
    Acmd *rgds_packet = (Acmd *)(pkt); \
    rgds_packet->words.w0 = ((u32)(op) << 24) | (params); \
    rgds_packet->words.w1 = RGDS_AUDIO_ADDRESS(addr); \
} while (0)
#define RGDS_AUDIO_PARAMS(f,n) ((((u32)(f) & 255u) << 16) | ((u32)(n) & 65535u))
#undef aADPCMdec
#undef aPoleFilter
#undef aS8Dec
#undef aLoadBuffer
#undef aPan
#undef aResample
#undef aSaveBuffer
#undef aSetLoop
#undef aLoadADPCM
#undef aFilter
#define aADPCMdec(p,f,a) RGDS_ACMD(p,A_ADPCM,RGDS_AUDIO_PARAMS(f,0),a)
#define aPoleFilter(p,f,g,a) RGDS_ACMD(p,A_POLEF,RGDS_AUDIO_PARAMS(f,g),a)
#define aS8Dec(p,f,a) RGDS_ACMD(p,A_S8DEC,RGDS_AUDIO_PARAMS(f,0),a)
#define aLoadBuffer(p,a,d,n) RGDS_ACMD(p,A_LOADBUFF,RGDS_AUDIO_PARAMS((n)>>4,d),a)
#define aPan(p,f,d,a) RGDS_ACMD(p,A_PAN,RGDS_AUDIO_PARAMS(f,d),a)
#define aResample(p,f,r,a) RGDS_ACMD(p,A_RESAMPLE,RGDS_AUDIO_PARAMS(f,r),a)
#define aSaveBuffer(p,d,a,n) RGDS_ACMD(p,A_SAVEBUFF,RGDS_AUDIO_PARAMS((n)>>4,d),a)
#define aSetLoop(p,a) RGDS_ACMD(p,A_SETLOOP,0,a)
#define aLoadADPCM(p,n,a) RGDS_ACMD(p,A_LOADADPCM,(u32)(n)&0xffffffu,a)
#define aFilter(p,f,n,a) RGDS_ACMD(p,A_FILTER,RGDS_AUDIO_PARAMS(f,n),a)
#endif
