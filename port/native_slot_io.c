#include "save.h"
#include "sram.h"
#include "ss_sram.h"
#include "file_select_state.h"
#include "native_save_session.h"
#include <string.h>

extern void rgds_load_slot(SramContext *ctx);
extern void rgds_erase_slot(FileSelectState *, SramContext *);
void Sram_EraseSave(FileSelectState *menu, SramContext *ctx) {
    int slot = menu->selectedFileIndex;
    if ((unsigned)slot >= 3) __builtin_trap();
    rgds_erase_slot(menu, ctx);
    /* The donor caches the primary before its first write. Mirror the
     * sealed bytes so a subsequent full-image copy cannot undo the repair. */
    memcpy(ctx->readBuff + gSramSlotOffsets[slot], &gSaveContext.save, sizeof(Save));
}

void Sram_OpenSave(SramContext *ctx) {
    rgds_load_slot(ctx);
    rgds_save_session_open(gSaveContext.fileNum);
}

/* Verification clears the stored checksum before testing a backup. Rebuild
 * it for every single-slot write, including repair and erased slots. Read
 * native words via memcpy to avoid aliasing Save as a u16 array. */
static void seal_slot(Save *save) {
    size_t pos;
    u16 sum = 0, word;
    _Static_assert(sizeof(Save) % sizeof(u16) == 0, "unaligned save size");
    save->info.checksum.value = 0;
    for (pos = 0; pos < sizeof(*save); pos += sizeof(word)) {
        memcpy(&word, (const u8 *)save + pos, sizeof(word));
        sum += word;
    }
    save->info.checksum.value = sum;
}

void rgds_slot_io(s32 address, void *data, size_t bytes, s32 direction) {
    if (data == &gSaveContext) {
        /* Slot spacing includes reserved bytes outside the live object. */
        if (direction != OS_WRITE || bytes != sizeof(SaveContext) + 0x28) __builtin_trap();
        seal_slot(&gSaveContext.save);
        bytes = sizeof(gSaveContext);
    }
    SsSram_ReadWrite(address, data, bytes, direction);
}
