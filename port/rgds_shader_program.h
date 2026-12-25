#ifndef RGDS_SHADER_PROGRAM_H
#define RGDS_SHADER_PROGRAM_H
#include "gl_dispatch.h"

/* Context-owned program slots have stable addresses for the lifetime of
 * every sealed replay record. The donor ABI treats this type as opaque. */
struct ShaderProgram {uint64_t key;uint32_t flags;GLuint id;GLint prim,env,fog,lod,plod,filter0,filter1,blend,pose,dither,dither_width,alpha_ref,blend_weight,decal_slope,sampler_loc[2];
    /* Derived DEC, KEEP depth-only, and combined variants. Programs
     * occupy stable slots until the entire context closes. */
    struct ShaderProgram *draw_variant[3];
    struct ShaderProgram *probe_variant;
};
#endif
