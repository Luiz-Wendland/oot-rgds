# P0: real donor interpreter on Linux

Pinned source: 2e5f586466b95fd64eb82914a1fc5e83e3de3f94. This change is deliberately narrow: the
portable donor array path is compiled as Linux, the PICA-specific CPU VBO
rewrite is kept inside the original 3DS guard, and no fake Citro3D symbols
or global __3DS__ macro are introduced. The interpreter, not the test, decodes
the F3DEX2 fills/scissor and emits triangle draws via its GfxRenderingAPI.

Apply to the isolated donor worktree (not the reference checkout):

```sh
git -C /home/luiz/dev/oot-rgds-native-integration apply --check \
  /home/luiz/dev/oot-rgds-native/patches/0001-donor-guard-citro3d-replay.patch
git -C /home/luiz/dev/oot-rgds-native-integration apply \
  /home/luiz/dev/oot-rgds-native/patches/0001-donor-guard-citro3d-replay.patch
bash tools/test-donor-renderer.sh /home/luiz/dev/oot-rgds-native-integration
```

The test compiles the actual donor translation unit against its actual headers,
checks undefined references via nm, links the existing SDL/GLES implementation
and exercises gfx_init -> gfx_start_frame -> gfx_run -> gfx_end_frame. It does
not replace gfx_pc.c. The small game-state symbols belong only to the test.
Pixel tests and frame-ready/draw/swap counters are the acceptance criteria.
No ROM is used. GitHub Actions runs this test with the pinned public checkout.
Host SDL uses its offscreen driver; this is not an RG DS device test.

Remaining: native recorded replay and GPU palette integration, full ARM64 ABI
and asset/addressing audit, special render targets, game loop, actual game-side
hooks and build. In particular donor Gwords are two unsigned ints; native
ARM64 pointers cannot be cast into the existing 32-bit command operands.
The donor ultratypes.h uses long for s32/u32, so LP64 also changes some data
layouts even though the fixture asserts the actual Gfx packet stays 8 bytes.
Do not fix that by blanket typedef replacement without auditing structures and
DMA/asset relocation. This fixture does not dereference a truncated host
pointer and does not prove full-game address compatibility.

## Observed LP64 failure and narrow correction

[First CI run](https://github.com/Luiz-Wendland/oot-rgds-native/actions/runs/47143272612):
the pinned interpreter compiled and linked, and no Citro3D/SVC symbols were
found by the nm check. The fixture rejected the Gfx size before any GLES draw.
Inspection of the real header found Gnoop's host-pointer union and
Gsetcolor's unsigned long color expanding the Gfx union on LP64. Patch 0003
makes only those wire fields and the four TexRect words fixed-width under
PORT_RGDS_NATIVE, preserving upstream's original declarations otherwise.
The fixture now asserts sizes and offsets explicitly; no removal of the
failure gate. Apply 0003 before running the command in this document.
This is not a general LP64 port: Mtx_t still uses long and s32/u32 are long,
and the 32-bit address operand needs a deliberate native address/asset
contract. No claim about actual gameplay pointers or other structures yet.

## Matrix ABI and real segmented geometry

Run 47143803027 reached and passed the fill/scissor pixel assertions and
frame/draw-ready/swap count gate. It failed the overly strict minimum
of three draw calls: the interpreter can batch vertex-coloured fills.
The fixture now prints draw/triangle counts and requires exactly six
triangles and at least one draw per frame; no requirement to split batches.

Patch 0004 fixes the observed LP64 size mismatch (Mtx=128, s32=8) by
making N64 scalar words and matrix words 32-bit under PORT_RGDS_NATIVE.
It enables the donor's existing little-endian matrix producer/consumer
routes, and avoids signed left shifts of negative fixed-point words.
The added geometry fixture links the real guMtxF2L/L2F code, tests signed
fractional translation, and uses the donor's segment table to pass a host
address without truncating it to a display-list operand. G_MTX, G_VTX and
G_TRI1 must produce the expected pixels. Apply 0004 after 0003.

The full game build still needs auditing: native pointers in embedded
assets, segment base assignment, DMA, overlay tables, OSMesg and S2DEX.
Correct Gfx/Mtx sizes alone do not prove full-game ABI compatibility.

Run 47144719222 applied patches 0001/0003/0004, but the matrix TU failed to
compile because the native glibc headers declare bzero/bcmp/bcopy with
size_t while the donor declares int-sized arguments. The fixture build now
compiles that unmodified-source-path matrix TU separately with the donor's
freestanding header world, LP64 size_t/pointer widths and the same native
macro, then links its object with the hosted SDL/GLES fixture. This follows
the original Makefile.3ds division rather than changing libc APIs for the
fixture. Full game/asset compilation remains pending.
