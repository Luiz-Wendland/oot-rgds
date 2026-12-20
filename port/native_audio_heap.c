#include "ultra64/ultratypes.h"
#include "alignment.h"
#include "buffers.h"

/* The game header is the single source of the LP64 soundfont reserve. */
_Static_assert(sizeof(gAudioHeap) == 0x200000, "native audio heap size");
ALIGNED(16) u8 gAudioHeap[sizeof(gAudioHeap)];
