#include "attributes.h"
#include "audio.h"

#include <rgds_audio_constants.h>

/* The header is LP64, but each entry retains the N64 u32 offset/size.
 * A single writable object guarantees the array follows the native header.
 * GNU C allows static initialization of a top-level flexible-array object. */
_Static_assert(sizeof(AudioTableEntry) == 16, "audio entry ABI");
_Static_assert(__builtin_offsetof(AudioTable, entries) == sizeof(AudioTableHeader), "audio table contiguity");
RgdsAudioTable rgds_gSampleBankTable __asm__("gSampleBankTable") = {
    {
#define DEFINE_SAMPLE_BANK(name, medium, cachePolicy) 1 +
#define DEFINE_SAMPLE_BANK_PTR(index, medium, cachePolicy) 1 +
#include "assets/audio/samplebank_table.h"
#undef DEFINE_SAMPLE_BANK
#undef DEFINE_SAMPLE_BANK_PTR
        0, 0, 0, { 0 },
    },
    {
#define DEFINE_SAMPLE_BANK(name, medium, cachePolicy) { RGDS_AUDIO_START(name), RGDS_AUDIO_SIZE(name), (medium), (cachePolicy), 0, 0, 0 },
#define DEFINE_SAMPLE_BANK_PTR(index, medium, cachePolicy) { (index), 0, (medium), (cachePolicy), 0, 0, 0 },
#include "assets/audio/samplebank_table.h"
#undef DEFINE_SAMPLE_BANK
#undef DEFINE_SAMPLE_BANK_PTR
    },
};
