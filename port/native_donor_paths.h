#ifndef RGDS_NATIVE_DONOR_PATHS_H
#define RGDS_NATIVE_DONOR_PATHS_H

/* Forced only for the reviewed translation units in Makefile.native.
 * Bind the RG DS byte layout and segmented pointers before selecting the
 * donor's little-endian math, static overlays and audio paths. Never pass
 * this selector to the renderer, hosted code or the rest of the game. */
#if !defined(PORT_RGDS_NATIVE) || defined(__3DS__)
#error Unexpected target for RG DS donor compatibility
#endif
#include "color.h"
#include "segmented_address.h"
_Static_assert(sizeof(Color_RGBA8_u32) == 4 &&
               __builtin_offsetof(Color_RGBA8_u32, r) == 0 &&
               __builtin_offsetof(Color_RGBA8_u32, a) == 3,
               "RG DS color channels must match the rest of the game");
#define __3DS__ 1

#endif
