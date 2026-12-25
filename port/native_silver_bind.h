#ifndef RGDS_NATIVE_SILVER_BIND_H
#define RGDS_NATIVE_SILVER_BIND_H
#include "ultra64.h"
/* Tentative declaration shares the actor's private counter. The donor
 * still owns initialization and increments; expose only a snapshot. */
static s16 sCollectedCount;
s16 rgds_silver_count(void) { return sCollectedCount; }
#pragma weak EnGSwitch_SilverRupeeTracker
#endif
