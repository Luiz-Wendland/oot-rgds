#ifndef RGDS_NATIVE_VROM_LOOKUP_H
#define RGDS_NATIVE_VROM_LOOKUP_H
#include <stdint.h>

/* The generated game-side tables use these exact LP64 layouts and row
 * order. No generated asset declarations are needed by the lookup core. */
typedef struct { void *romStart,*romEnd,*native; } VromMapEntry;
typedef struct { uintptr_t start,end; unsigned changed; } RgdsVromRange;
struct RgdsVromTable {
    const VromMapEntry *map;
    const RgdsVromRange *mapped,*retired;
    unsigned count,retired_count;
};
#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(VromMapEntry)==24,"generated VROM map ABI");
_Static_assert(sizeof(RgdsVromRange)==24,"generated VROM range ABI");
#endif

enum RgdsVromResult {
    RGDS_VROM_INVALID=-1,
    RGDS_VROM_UNCLAIMED=0,
    RGDS_VROM_MAPPED=1
};
/* Trusted sorted, disjoint table intervals, paired in generated order.
 * Retired ranges have precedence over mapped and unclaimed addresses.
 * exact requires a complete mapped file; changed layouts always require
 * this. No bytes are copied, and source is assigned only on success.
 * Zero-length operations are handled by the donor-facing adapters. */
enum RgdsVromResult rgds_vrom_lookup(const struct RgdsVromTable *t,
    uintptr_t start,uint32_t size,int exact,const unsigned char **source);
#endif
