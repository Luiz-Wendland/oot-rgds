#ifndef RGDS_ABI_AUDIO_H
#define RGDS_ABI_AUDIO_H
#include_next "audio.h"

/* Shift unsigned bytes, including commands with the high bit set. */
#undef AUDIO_MK_CMD
#define AUDIO_MK_CMD(a,b,c,d) (((u32)(u8)(a)<<24) | ((u32)(u8)(b)<<16) | ((u32)(u8)(c)<<8) | (u32)(u8)(d))
#undef AUDIO_RELOCATED_ADDRESS_START
#define AUDIO_RELOCATED_ADDRESS_START 0x00100000u

/* Use the donor's field types but allow static initialization of all entries. */
typedef struct {
    AudioTableHeader header;
    AudioTableEntry entries[];
} RgdsAudioTable;
_Static_assert(__builtin_offsetof(RgdsAudioTable, entries) == 24, "LP64 audio header");
#endif
