#include "ultra64.h"
#include "n64dd.h"

/* Cartridge-only build: probing finishes without loading a disk overlay. */
u8 D_80121210, D_80121211, D_80121212;
vu8 D_80121213, D_80121214;

void func_800AD410(void) {
    if (D_80121210) return;
    D_80121211 = 0;
    D_80121210 = 1;
}

void func_800AD488(void) {
    if (!D_80121212) D_80121210 = 0;
}

/* Retail disk hooks have no device. Keep the real prototypes, including
 * deterministic status returns, and leave the native printf owner alone. */
void func_801C6EA0(Gfx **dl) { (void)dl; }
s32 func_801C70FC(void) { return 0; }
void func_801C7268(void) {}
s32 func_801C7658(void) { return 0; }
s32 func_801C7818(void) { return 0; }
void func_801C7C1C(void *dest, s32 offset, s32 size) {
    (void)dest; (void)offset; (void)size;
}
void func_801C7E78(void) {}
void n64dd_SetDiskVersion(s32 version) { (void)version; }
