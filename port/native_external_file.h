#ifndef RGDS_NATIVE_EXTERNAL_FILE_H
#define RGDS_NATIVE_EXTERNAL_FILE_H
#include "native_external_load.h"

/* Owns private staging and exact EOF read, not the linker trust record.
 * Caller supplies the trusted ranges/identity/digest and page size.
 * Cache path takes precedence; fallback is permitted only on ENOENT.
 * No symlinks or non-regular input. All game writes occur in Restore,
 * after complete validation and authentication. */
RgdsExternalResult rgds_external_restore_file(uint32_t page_size,unsigned char trust[68],
    const RgdsExternalRange *ranges,size_t count,int portable);
#endif
