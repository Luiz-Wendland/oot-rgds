#include "attributes.h"
#include "audio.h"
#include "versions.h"

#include <rgds_audio_constants.h>

/* The header is LP64, but each entry retains the N64 u32 offset/size.
 * A single writable object guarantees the array follows the native header.
 * GNU C allows static initialization of a top-level flexible-array object. */
_Static_assert(sizeof(AudioTableEntry) == 16, "audio entry ABI");
_Static_assert(__builtin_offsetof(AudioTable, entries) == sizeof(AudioTableHeader), "audio table contiguity");
RgdsAudioTable rgds_gSequenceTable __asm__("gSequenceTable") = {
    {
#define DEFINE_SEQUENCE(name, seqId, storageMedium, cachePolicy, seqFlags) 1 +
#define DEFINE_SEQUENCE_PTR(seqIdReal, seqId, storageMediumReal, cachePolicyReal, seqFlags) 1 +
#include "tables/sequence_table.h"
#undef DEFINE_SEQUENCE
#undef DEFINE_SEQUENCE_PTR
        0, 0, 0, { 0 },
    },
    {
#define DEFINE_SEQUENCE(name, seqId, storageMedium, cachePolicy, seqFlags) { RGDS_AUDIO_START(name), RGDS_AUDIO_SIZE(name), (storageMedium), (cachePolicy), 0, 0, 0 },
#define DEFINE_SEQUENCE_PTR(seqIdReal, seqId, storageMediumReal, cachePolicyReal, seqFlags) { (seqIdReal), 0, (storageMediumReal), (cachePolicyReal), 0, 0, 0 },
#include "tables/sequence_table.h"
#undef DEFINE_SEQUENCE
#undef DEFINE_SEQUENCE_PTR
    },
};
