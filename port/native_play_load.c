/* Game-side bounds-checked Play_LoadFile override for src/code/z_play.c. */
#include "dma.h"
#include "play_state.h"
#include "native_scene_bounds.h"

void *Play_LoadFile(PlayState *this, RomFile *file) {
    u32 size = NativeScene_FileSize(file);
    void *allocp;

    if (THA_GetRemaining(&this->state.tha) < 0 ||
        (u32)THA_GetRemaining(&this->state.tha) < size) {
        PortRgds_SceneFault("scene file allocation", file->vromStart, size);
    }
    allocp = GAME_STATE_ALLOC(&this->state, size, "../z_play.c", 4692);
    if (!allocp || DMA_REQUEST_SYNC(allocp, file->vromStart, size, "../z_play.c", 4694) != 0) {
        PortRgds_SceneFault("scene file DMA", file->vromStart, size);
    }
    return allocp;
}
