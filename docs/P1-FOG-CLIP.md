# P1.2 fog and clipping

Reference: cacuracaptors/oot-miyoomini @ 2a7f3799, port/gfx/gfx_rsp.c
vertex load and project(). Recalculate projected fog for clipped polygons
before the NoN depth clamp; do not mix saturated behind-eye alpha into
visible ground. The native-only patch leaves the donor's guard band,
edge ordering, UV/RGB interpolation, replay position recipes and topology
unchanged. No extra draws, shader variants, passes or readbacks.
The fixture checks actual patched functions, with subdivision/submission
stubbed, and a separate GLES test checks screen-linear shade alpha and
primitive-alpha fog. Canonical clipped attributes remain shared across
alternate poses; the alternate-only admission path remains unchanged.
Neither is an exact per-pose RSP implementation. G_FOG at draw time
matches Miyoo's reprojection predicate; non-fog alpha is unchanged.
Physical acceptance: paired Kokiri/Kakariko, floors near camera, room
boundaries, underwater, title, 20/30/60, 320x240 with both screens.
Measure CPU/GPU frame times and GPU_ACTIVE. Do not infer Mali performance
from host/census tests. P0 remains separate.
