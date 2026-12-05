# Native replay integration (development)
 
The pinned donor's original group-tag matching, camera/rigid-matrix
interpolation, skinned vertex history, parallel matrix stacks and affine
recipes for split vertices are used by patch 0005. The native path does one
GBI walk and produces a record of canonical shade/UV/material data and two
alternate clip-space positions. GLES uploads the combined stream once and
chooses the pose in its vertex shader. Each pose rasterizes new triangles.
Texture cache uploads during recording retain the old GL texture version.
Shader, viewport, scissor, blend, depth, constants and sampler state are
recorded per batch. The record fails explicitly if a capacity is exceeded.
No Citro3D, IPC, framebuffer duplication or fake swap counts.

Patch 0006 enables portable actor, shadow, limb, skin, skybox and camera tags
in game code. It retains the original cut/teleport handling. It does not
solve the donor's full native pointer or asset layout assumptions.

Loop boundary: after one game logic tick builds its display list,
call gfx_rgds_record_frame(dl) once. Use rgds_platform_draw_pose(1..3)
and rgds_platform_present_pose() from the existing 20 Hz frame_clock ops.
Do not call gfx_run again or gfx_end_frame for the same record.
The first frame has no history. The platform calls input once per tick.
The fixture runs the actual donor tagged display list, modifies a signed
matrix and skinned vertex positions, checks distinct pixels for the
three poses, and asserts a single interpreter walk/upload.

This is the processed-vertex replay route, not the donor's full raw
GPU-palette route. Original clipping/culling is based on the canonical
pose and lighting/fog/UV attributes are retained as in donor CPU replay.
Near-eye, changed visibility, depth/image targets, DMA, native asset
layouts, game loop, and audio mixer still require integration and
validation. No gameplay or performance claim, no ZIP. CI runs the
ROM-free fixture on the hosted renderer. The full game build needs local
USA 1.0 assets and a compatible address contract.
