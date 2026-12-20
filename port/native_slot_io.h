#ifndef RGDS_NATIVE_SLOT_IO_H
#define RGDS_NATIVE_SLOT_IO_H
#include "native_save_session.h"
/* Only z_sram uses a guest KSEG1 cartridge address. Never apply this
 * conversion to a native buffer or to a CPU pointer from another unit. */
#undef OS_K1_TO_PHYSICAL
#define OS_K1_TO_PHYSICAL(x) ((x) == 0xA8000000u ? SRAM_DEVICE_ADDR : RGDS_PHYSICAL(x))
#define SsSram_ReadWrite rgds_slot_io
#define Sram_OpenSave rgds_load_slot
#define Sram_EraseSave rgds_erase_slot
#endif
