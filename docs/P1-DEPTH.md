# P1.1 — depth fidelity

Branch: feat/p1-graphics-fidelity. P0 remains separate.

## Reference and scope

- Miyoo pinned 2a7f3799: port/gfx/gfx_priv.h gx_zcomp/gx_zdecomp;
  port/gfx/gfx_tri.c gx_pipe_px and tri_setup. Its comparison tolerance
  is not added to the Z written to memory. The stock donor SDK DEC
  render modes all request Z_CMP and omit Z_UPD.
- The donor zbuffer_port.c encoder is already equivalent to the Miyoo
  exponent/mantissa encoding across the valid Z18 domain; verify rather
  than replace it. The ROM-free fixture checks every Z18 and Z14 code,
  guards the all-ones case of the reference CLZ, and exercises actual
  native CPU read coordinates and D24 mapping with the donor calibration.
  D24-to-Z18 conversion retains the original +1 screen-Z-unit bias and
  integer truncation until hardware comparison can justify a change.
- GLES D24 snapshot uses roundEven rather than adding 0.5 in float.
  It does not implement compressed depth comparison or RDP delta-Z.
- Polygon offset now applies only when the draw is a DEC with compare
  enabled and depth writes disabled. This preserves ordinary road and
  shadow decals and the optional slope tolerance, without modifying Z
  writes. Both direct and replay state use the same effective predicate.
  A custom DEC+Z_UPD draw falls back to unbiased strict LEQUAL: the
  correct compare-tolerance-plus-unbiased-write semantics are not
  expressible by this fixed-function path. This is a deliberate limited
  fidelity tradeoff, not an exact RDP implementation.

## Validation

The GLES fixture covers exact depth codes, read-only sloped decals,
occluders, four resolutions, canonical depth, and the new compare/write
matrix. The new write fixture compares the entire canonical depth
snapshot against an otherwise identical non-DEC draw and checks that
a coplanar ordinary draw still passes LEQUAL, in immediate and three-pose
replay paths. No additional draw, target, shader variant, readback or
per-fragment work is introduced in gameplay. Test readbacks only.

The ROM-free census runs the patched donor CPU conversion fixture.
Automated Mesa/host results are not measurements on Panfrost. Before
accepting P1.1 on hardware, capture paired images and timing with roads
and Link's shadow on slopes, occluders, light glows, lens flare, and
Lens of Truth, at 320x240 with both screens and 20/30/60 modes. Keep
Vanishing Paths off/on as a separate controlled variable. No blanket
increase of bias, compressed GL depth writes, or framebuffer sampling
is justified by the current evidence.

## D24 storage versus normalized sampling

The initial exact-code test conflated two operations. On Mesa llvmpipe
(LLVM 19.1.7), GL_NV_read_depth reports the original stored D24 codes
0x7fffff, 0xfffffd and 0xfffffe, while texelFetch returns floats that
reconstruct 0x800000, 0xfffffe and 0xffffff respectively. The last code
aliases the clear value. No shader arithmetic can recover an integer
once distinct stored codes have become the same float.

Keep roundEven, which fixes the separate high-half odd rounding problem.
The fixture checks actual D24 sampling within one unit of the independent
storage read (where exposed), logs discrepancies and requires exact
endpoints. A second test feeds correctly rounded normalized floats through
an R32F texture to the actual snapshot shader and requires exact equality
for every tested code; the old floor(x+0.5) fails this strict assertion.
The test restores the original D24 attachment before further drawing.
There is no new production pass, readback or texture. Do not treat the
one-unit sampler limit as a proof of exact Panfrost readback. In particular,
near-far-plane aliasing may affect the sun's clear-depth sentinel.
Investigate direct read depth support and timing on the device before
changing the production path; do not add a blanket bias or driver-specific
arithmetic to the portable shader.
