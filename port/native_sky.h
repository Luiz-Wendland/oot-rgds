#ifndef RGDS_SKY_H
#define RGDS_SKY_H
#include "gfx.h"
/* The sky needs interpolation groups but no stereo depth commands. Drop
 * both tags without consuming display-list space. */
#undef gDPNoOpTag
#define gDPNoOpTag(pkt,tag) ((void)0)
#endif
