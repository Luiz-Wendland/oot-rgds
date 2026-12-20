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
