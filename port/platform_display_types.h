#ifndef RGDS_PLATFORM_DISPLAY_TYPES_H
#define RGDS_PLATFORM_DISPLAY_TYPES_H
#include <stdint.h>

/* Geometry is an observation of the current drawable, not a model guess.
 * Desktop windows may not have a two-panel 4:3 stack. */
struct RgdsDisplayGeometry {
    int width,height,panel_width,panel_height,stacked_4_3;
};
/* Host wall intervals within successful draw callbacks. Not GPU timer
 * results; the outer frame-clock draw span includes these intervals. */
struct RgdsPoseHostStats {
    uint64_t composed,hidden,geometry_ns,finish_ns,compose_ns,timed,clock_invalid;
};

#endif
