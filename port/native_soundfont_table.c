#include "attributes.h"
#include "audio.h"

#include <rgds_audio_constants.h>

/* The header is LP64, but each entry retains the N64 u32 offset/size.
 * A single writable object guarantees the array follows the native header.
 * GNU C allows static initialization of a top-level flexible-array object. */
_Static_assert(sizeof(AudioTableEntry) == 16, "audio entry ABI");
_Static_assert(__builtin_offsetof(AudioTable, entries) == sizeof(AudioTableHeader), "audio table contiguity");
RgdsAudioTable rgds_gSoundFontTable __asm__("gSoundFontTable") = {
    {
#define DEFINE_SOUNDFONT(name, medium, cachePolicy, sampleBankNormal, sampleBankDD, nInstruments, nDrums, nSfx) 1 +
#include "assets/audio/soundfont_table.h"
#undef DEFINE_SOUNDFONT
        0, 0, 0, { 0 },
    },
    {
#define DEFINE_SOUNDFONT(name, medium, cachePolicy, sampleBankNormal, sampleBankDD, nInstruments, nDrums, nSfx) { RGDS_AUDIO_START(name), RGDS_AUDIO_SIZE(name), (medium), (cachePolicy), ((sampleBankNormal) << 8) | (sampleBankDD), ((nInstruments) << 8) | (nDrums), (nSfx) },
#include "assets/audio/soundfont_table.h"
#undef DEFINE_SOUNDFONT
    },
};
