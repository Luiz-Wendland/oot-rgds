#ifndef SEGMENT_SYMBOLS_H
#define SEGMENT_SYMBOLS_H
#include "ultra64/ultratypes.h"
#include "versions.h"
/* Parse the two extern icon declarations before the generated address
 * constants use those names. The access macros expand at their call sites. */
#include "interface.h"
/* The generated plan precedes the donor's default constants in -I order. */
#include <3ds_segment_consts.h>
#define DECLARE_SEGMENT(name)
#define DECLARE_ROM_SEGMENT(name)
#define DECLARE_BSS_SEGMENT(name)
#define DECLARE_OVERLAY_SEGMENT(name)
#endif
