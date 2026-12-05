# P1.4 — independent alpha compare and coverage

Reference: Miyoo 2a7f3799 port/gfx/gfx_tri.c gx_pipe_px alpha/coverage
test. It rejects CVG_X_ALPHA values below 32, and independently rejects
G_AC_THRESHOLD values below the G_SETBLENDCOLOR alpha byte. The donor
ignored the blend-color command and conflated these tests with arbitrary
fixed limits (7/48) selected by host blend state. Opaque threshold
materials could have their combiner alpha removed before testing.

Patch 0110 records the game's blend-alpha register and sends it through
GfxCombineConsts only for a live threshold. For ordinary 1/2-cycle
materials, threshold and coverage are separate key bits, both retain
combiner alpha even if blending is off, and the CPU folds simultaneous
limits into one uniform. The normal float combiner is compared as
round-to-nearest byte via (reference-0.5)/255. The CC8 reference is
compatible. Equality passes, including reference zero. Coverage32 is
the Miyoo single-sample approximation, not exact multisample RDP
coverage. It replaces the former blend-dependent cutoff only in color
cycles. COPY/FILL keep their prior policy. Existing fixed-function
blender and the lens KEEP_COLOR path remain unchanged.

The donor's src/code/z_rcp.c setup display list initializes blend color
alpha to 8; src/code/z_actor.c Actor_DrawLensActors uses threshold and
depth writes for both lens masks. The fixture covers the memory-only
blend mode and tests depth rejection, not just invisible pixels.
Do not hardcode 8 in the general decoder: actual display lists may
change the register.

Replay snapshots the threshold in the same constant struct, prevents
merging draws with differing live references, uploads it only for the
threshold shader and preserves it through all three poses. No extra
draws, FBOs, readbacks in gameplay, framebuffer sampling, MSAA or
kernel changes. Thresholded materials add one uniform when necessary;
coverage-only compares a constant. Existing non-threshold material
keys/call budgets remain unchanged. A previously pruned live alpha
texture must now be fetched when its actual test requires it.

The GLES fixture checks the decoder flag matrix and 128 actual color
and depth cases, including equality, 0/8/31/32/128/255 boundaries,
combined tests, opaque and blended draws, lens memory preservation,
and immutable replay after a register change. CI is ROM-free; hardware
acceptance needs vegetation, fences, particles, shadows, both Lens
of Truth modes and HUD at 320x240 with two screens and 60 FPS target.

Remaining: ALPHA_CVG_SEL, actual coverage accumulation, alpha dither
mode, nonstandard blend muxes and two-cycle memory blend semantics.
Do not claim exact RDP coverage or promote a software framebuffer
implementation without measured target benefit.

## Alpha coverage selection and dither compare

Miyoo gx_pipe_px first tests the combiner alpha (CVG_X_ALPHA and
alpha compare), then substitutes full alpha for ALPHA_CVG_SEL without
CVG_X_ALPHA. Patch 0111 implements this order for native 1/2-cycle
materials. The decoder keeps alpha live when any test uses it; if
coverage replaces it and there is no test, the alpha expression can be
pruned. The existing combiner decoder retains cycle-0 alpha if RGB
needs it. The replacement occurs after discard, not before. This is
a single-sample full-coverage approximation, not actual RDP CVG bits.

For G_AC_DITHER (mode 3), use Miyoo's fixed Bayer threshold
16*matrix[y&3][x&3]+8. Compute the exact 4x4 matrix with bit operations,
using canonical top-down coordinates so resolution scaling does not
change the threshold grid. Combine with coverage32 using max. Do not
conflate alpha compare with optional RGB555 dithering or hardware random
alpha dither. The same flags and target-width uniform are immutable per
record; no additional textures, framebuffer reads or passes are used.
The test exercises the flag matrix, fixed-function blended output with
coverage selection, original alpha discard/depth, and all 16 dither
positions for multiple byte alphas in 320x240 and 640x480, including all
three replay poses and simultaneous RGB555.

Nonstandard blend muxes and exact memory feedback still need a separate
classification: do not approximate arbitrary normalized RDP blender
weights with additive GLES blend factors. Physical Panfrost performance
and visuals remain unmeasured.

## Representable blender muxes

Patch 0112 classifies the SDK's blender muxes using the active cycle,
FORCE_BL and, in two-cycle mode, whether the first stage is a local
pass-through or fog mix. The final supported stages are replace,
preserve memory, conventional input-alpha source-over, shade-alpha or
fog-register-alpha source-over, and RM_ADD (G_BL_A_FOG, G_BL_1).
For RM_ADD, Miyoo blend_cycle uses normalized weights A/(A+255) and
255/(A+255), not unnormalized additive blending. Compute the former
on the CPU at draw-state upload, use it as the final source alpha.
This is the Miyoo normalization model, not proof of exact RDP ADD.
The fog first stage remains the existing normalized GLES mix.
Ordinary blending uses its previous fixed-function call path. These
fused cases add no framebuffer feedback, draws, passes or readbacks.
Only register-weight variants upload one additional uniform; the
existing immutable fog constant snapshot also retains the weight.
Combiner alpha compare and coverage always precede final blend-factor
substitution. Preserve original alpha only when needed; opacity of
host RGBA is not a substitute for true N64 framebuffer coverage.
If either cycle cannot be represented by this limited plan, retain the
legacy donor approximation. In particular, two memory-dependent cycles,
A_MEM normalization and other arbitrary mux sources are not claimed.
The fixture exercises actual colors/depth for 10 raw mux configurations,
including a conflicting inactive cycle, fog+source-over, fog+ADD,
threshold rejection and immutable replay. Physical performance and
visual comparison are still required.
