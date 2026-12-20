#ifndef SEGMENTED_ADDRESS_H
#define SEGMENTED_ADDRESS_H
#include "ultra64.h"
#include <stdint.h>

extern uintptr_t gSegments[NUM_SEGMENTS];

/* Below the native mapping window only null and 4:24 references are legal. */
static inline void *PortSegmentedToVirtual(uintptr_t address) {
    uintptr_t base, offset;
    if (!address || address >= 0x10000000u) return (void *)address;
    base = gSegments[SEGMENT_NUMBER(address)];
    offset = SEGMENT_OFFSET(address);
    if (!base || offset > UINTPTR_MAX - base) __builtin_trap();
    return (void *)(base + offset);
}
/* Preserve the two evaluations of the guest macro. Effects pass RNG calls
 * here, and consuming only one random number changes later game state. */
#define SEGMENTED_TO_VIRTUAL(addr) ((void)(addr), PortSegmentedToVirtual((uintptr_t)(addr)))
#endif
