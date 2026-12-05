# P1.3 — first combiner increment

Reference: cacuracaptors/oot-miyoomini @ 2a7f3799,
port/gfx/gfx_tri.c comb_decode, gx_pipe_px and cc_calc.
Miyoo runs comb.cy[1] for one-cycle and retains all four combined
channels for the second cycle. The pinned donor used mux 0 for one-cycle
and forced both alphas opaque when the final blender did not need alpha,
even if second-cycle RGB read COMBINED_ALPHA. Patch 0108 fixes these
two native-only CPU decoder decisions. It preserves the existing
texture routing policy and the same 64-bit shader-key layout.
No shader arithmetic, additional draw, pass, readback or texture
allocation is introduced in gameplay by this patch. A previously
incorrectly pruned texture dependency must now be sampled if actually
required by the material.

Regression: compile the actual patched decoder with raw mux words and
assert exact key, texture usage, one-cycle selection, opaque alpha
dependency and dead dependency pruning. GLES tests use the exact
decoded key, sample a known tile alpha, and check the output color and
opacity in immediate rendering and all three replay poses.

Precision remains a separate issue: Miyoo cc_calc rounds integer
(A-B)*C/256 before adding D and clamps each cycle; GLES currently uses
normalized floats and clamps each cycle. That is not a bit-exact match,
nor is the Miyoo approximation proof of exact RDP signed intermediate
behavior. Do not globally change the shader to integer ALU or change
texture routing, LOD/noise semantics, or alpha coverage without
reference vectors and target performance evidence. Physical validation
still required at 320x240, both screens, including title, Kokiri,
Kakariko, portals, cutouts and translucent materials.

## Byte-domain arithmetic A/B reference

Miyoo cc_calc evaluates clamp(floor(((A-B)*C+128)/256)+D,0,255).
The normal GLES path evaluates normalized floats with clamp per cycle.
For example, 255*255/256 rounds to 254, not 255. The experiment keeps
byte-domain values in highp float (the integer products and power-of-two
division are exactly representable), so it does not require integer ALU
or a CPU rasterizer. Both cycles retain RGBA; final conversion precedes
the existing fog, alpha test and RGB555 logic. Texture/vertex sources
are rounded to bytes first. This matches the Miyoo arithmetic on byte
inputs, not its full texture, interpolation or signed RDP semantics.

RGDS_SHADER_OPT_CC8_REFERENCE is a separate shader-key bit. The native
interpreter only requests it for 1/2-cycle draws if the committed
RGDS_P1_CC8_REFERENCE_ENABLED header constant is changed to 1. Default
is 0: normal builds retain their previous shader arithmetic and cache
keys, with no extra work per fragment. For an A/B hardware test make a
separate local commit changing this constant, use a fresh private build
workspace, and record build identities. Do not edit the P0 trust pin or
publish private ELF/ROM. The source digest includes the changed header.
The reference variant may increase ALU and register pressure; promotion
requires measured GPU_ACTIVE and frame times plus visual improvement.

The host fixture tests 128 distinct RGBA inputs for each of one and two
cycles against portable scalar integer arithmetic, in direct and all
three replay poses. It checks all four bytes exactly, signed products,
saturation, and distinguishes shader variants even for 255*255. No
physical results yet. Keep ordinary builds unchanged until A/B evidence.
