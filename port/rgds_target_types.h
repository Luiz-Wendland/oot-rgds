#ifndef RGDS_TARGET_TYPES_H
#define RGDS_TARGET_TYPES_H
#include "gl_dispatch.h"

/* Resource descriptor shared by target ownership and draw state.
 * Contains names/dimensions only, never record or scheduling policy. */
struct UpperTarget {GLuint fbo,color,depth;int width,height;};
#endif
