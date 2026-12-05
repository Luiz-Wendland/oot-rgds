# P1.5 TMEM / texture fidelity

Scope: the native GLES/Panfrost source-view texture importer (pinned 3DS
donor 2e5f586466b95fd64eb82914a1fc5e83e3de3f94). Reference:
cacuracaptors/oot-miyoomini 2a7f3799fc56d76db6587f0770b2585de25bf8a5,
port/gfx/gfx_rdp.c, cmd_loadtile and tmem_at.

## Matching LOADTILE pitches

Miyoo stores RGBA32 RG and BA in separate TMEM banks, each addressed
with line * 8 bytes per row, and undoes the odd-row half-word swap
when sampling. The donor's decoded logical byte stream interleaves
RGBA; its RGBA32 decoder expects twice the RDP line bytes. Previously,
gfx_gather_texture used only one bank's line and skipped row staging
entirely when the source row equalled the source stride. A narrow
RGBA32 load or padded contiguous I8 tile could place the next row
in the preceding row's padding, or truncate the image.

Patch 0113 retains the load descriptor pitch in the two existing
source slots and the texture cache key. Matching-pitch loads with
valid source rows gather to the correct logical row stride (2x bank
pitch for 32b), including full-width rows. LOADBLOCK and unmatched
pitch cases retain the old behavior. No new uploads for replay poses,
new renderer, filter override, or kernel changes.

The actual GBI -> GLES fixture tests an asymmetric 5x3 RGBA32 image,
both tight and strided 9-texel sources at the same address, padded I8,
ordinary RGBA32 LOADBLOCK, and invalidation after an overlapping
source write. It compares exact intended texels in immediate draws
and all three replay poses. CI must pass; a private ARM64 rebuild and
Mali hardware validation remain required.

## Remaining boundaries

This is not a complete TMEM emulator. The source-view design still
collapses nonzero TMEM addresses to one slot, cannot reproduce partial
overlapping writes, uninitialized/preserved padding, arbitrary load
versus render pitch changes, RGBA32 bank wrap or LOADBLOCK DXT line
layout in general. It intentionally does not make claims about these
cases or substitute a CPU rasterizer. Existing CI4/CI8 TLUT bank
and type, swizzle provenance, mirror+clamp, cache rollover and source
range regressions remain required. Next review: actual mask/shift,
palette and filtering semantics versus the pinned Miyoo reference.

## Independent wrap/mirror mask periods (0114)

The pinned Miyoo gfx_tri.c shift_coord/wrap_coord applies the signed
coordinate shift, tile origin, then the independent power-of-two mask
and optional mirror. The donor already implements shifts 0..15 but
only used masks to turn zero-mask wrap/mirror into clamp; GLES repeated
at decoded texture width/height instead of the declared mask. This patch
stores S/T masks, adds nonclamped periods to the decoded cache identity,
and compacts a decoded prefix in-place when the requested mask period
is smaller than the loaded dimension. Existing GLES repeat and mirror
sampling then use the right period; no added shader work or per-frame
upload and no new buffer allocation. Both axes may differ, and the same
source may return to its former cache entry. Clamped axes, masks larger
than decoded extent, and arbitrary TMEM contents remain on the existing
path; do not claim full mask/clamp emulation. The original lens fixture
remains required. The real GBI fixture covers different S/T periods,
mirror, mask zero, shifts 1 and 15, repeated original cache identity,
direct and all three poses. CI still needs to confirm this new patch.

0113 passed the visual suite (47459511706) and host regression / partial
ARM64 diagnostics (47459511705). Full link of the updated P1.5 source
is still required; prior 720-object result belongs to af1fcbe.

## Exact CI palette cache identity (0115)

The old 32-bit palette hash was the only content check. Distinct opaque
RGBA5551 palettes beginning {44263,17581,28475} and {32195,25855,44157},
then zeros, collide at 0x688d317b for CI4 and 0xf562a6fb for CI8 (including
hash | 1). Identical source address, size and tile settings could therefore
select a texture with the wrong palette. Keep the existing lazy hash as
prefilter, compare only the relevant 16 or 256 palette entries on a
candidate hit, and store the snapshot on miss. Non-CI lookups do not
compare or copy palettes. Cost: at most 256 KiB additional static cache
storage (512 nodes * 512 bytes), and a memcmp only for a matching CI
candidate. Do not claim a Mali performance gain without measurement.
The actual GBI fixture tests CI4 bank 7, partial TLUT loads, CI8 full
palette, exact known hash collisions and return to A, direct and replay.
No change to palette interpretation or filtering. Pending CI.

## Physical word shadow for overlapping LOADBLOCK (0116)

The pinned Miyoo cmd_loadblock/tmem_word and tmem_at store 512 64-bit
words, swap 32-bit halves according to the DXT accumulator at load,
and undo the odd-row swap at sampling. Previously all nonzero TMEM
addresses shared one source slot. This bounded implementation records
full-word, non-32b, matching-size LOADBLOCK writes in a physical 4 KiB
shadow with a per-word 64-bit owner serial. It preserves old words on
partial overwrite, wraps word addresses, and imports a composed tile
when its base differs from the latest source slot or its words have
multiple owners, provided the entire view is known. The ordinary
source-view cache remains for homogeneous loads. Composite cache
identity uses the base, maximum contributing owner, existing tile and
palette identity; RAM invalidation does not discard the snapshot.
Existing GLES replay texture generations retain each draw's content.

The actual GBI fixture tests distinct nonzero bases, overwrite of one
odd row, a separate view of that row, an interior alias, unrelated
retained content, full restore, direct draw and all three replay poses.
The shadow currently invalidates proof after unsupported loads
(including LOADTILE, RGBA32, nonmatching sizes and partial words), and
invalidates the relevant upper words on TLUT writes. It does not claim
full TMEM/TLUT aliasing, mixed LOADTILE/LOADBLOCK, or arbitrary masks.
Existing lens mirror+clamp stays on the original path. Additional
cost: 4 KiB physical bytes, 4 KiB owner tags, 512 bytes view keys and
an 8-byte revision per cache node. Aligned loads use one word read and
byte swap; shadow gathering and cache revisions may add work for
composite views. Hardware overhead is unmeasured. No new GL calls for
normal cache hits or per-pose decoding. Pending CI and full ARM64 link.

0114 and 0115 passed real-donor visual CI (47460803572) and general
regressions / partial ARM64 diagnostics (47460803593).

## Partial LOADTILE and RGBA32 bank shadow (0116 extension)

0116 LOADBLOCK passed the real donor visual suite (47463190209) and
host / partial ARM64 diagnostics (47463189837). The extension follows
Miyoo cmd_loadtile/tmem_at at the pinned commit: LOADTILE writes exactly
its row bytes, swaps 32-bit halves on odd rows, wraps at 4 KiB, and
splits RGBA32 RG and BA into banks separated by 0x800 bytes. A 512-byte
validity mask records known bytes per physical word, including partial
writes without fabricating padding. Full-word source copies use the
existing endian-aware fast path. Composite reads require every word in
the requested footprint to be fully known; otherwise the previous
source-view path is retained. RGBA32 composite staging interleaves the
banks for the unchanged decoder. Ordinary homogeneous imports retain
the previous source cache. Additional CPU work and cache churn have not
been measured on Mali; no extra GLES calls are added to replay poses.

New actual GBI fixture: mixed LOADBLOCK/LOADTILE, a narrow strided source
subrect, an odd row, address wrap, independent RGBA32 BA bank overwrite
by I8, and restore in direct rendering and three replay poses. Pending
CI. Direct 4b LOADTILE, mismatched sizes, fractional load coordinates,
RGBA32 LOADBLOCK, partial LOADBLOCK and full TLUT aliasing remain outside
this bounded shadow. No claim of complete TMEM or hardware validation.

## RGBA32 LOADBLOCK and non-32b tail (0116 extension)

The preceding LOADTILE and RGBA32 bank fixture passed visual CI
47464835182; host regressions and partial ARM64 diagnostics passed
47464835178. The next extension follows the pinned Miyoo cmd_loadblock:
RGBA32 computes DXT parity for each pair of input texels (8 source
bytes), with RG and BA half-words at the two physical bank addresses.
Writes are performed in order, preserving the untouched half or single
texel when valid. Bounded 8/16-bit LOADBLOCK now zero-fills its last
physical word as the reference does, without reading past the input
bytes. Size mismatch still invalidates proof (explicit unsupported
sentinel, not RGBA32). A full-known footprint larger than the last
source block takes the composite path. No extra GLES operations or
per-pose loads are introduced; hardware cost remains unmeasured.

New fixture compares actual GBI/GLES pixels after a distinct nonzero
load, RGBA32 two-row DXT load, a one-texel odd-row overwrite, independent
physical alias, a mixed RGBA32 LOADTILE, full restore and a 3-byte I8
block tail in direct draws and three replay poses. Pending CI.
Direct 4b loads, nonzero/fractional LOADBLOCK origins, full TLUT aliasing,
and cases with unknown footprint bytes remain outside the shadow.

## Fixed-five-bit three-point filter (GLES)

The preceding RGBA32 LOADBLOCK visual CI 47465688461 passed. The pinned
Miyoo gfx_tri.c gx_tex_sample chooses a triangle using floor-truncated
five-bit S/T fractions, then rounds signed weighted channel differences
with (num+16)>>5. The old native shader had continuous fractions and
only rounded at framebuffer output. The shader now uses the same
fraction and byte-domain rounding, with three nearest samples (not four),
highp sampler precision and no additional GL calls, uploads or uniforms.
Point sampling and the existing donor coordinate origin convention stay
unchanged. Filtering stays independent of the presentation CRT filters.

The real GLES fixture checks exact RGB values against an independent C
oracle for 11 cases including fractional coordinates between 1/32 steps,
both triangles, diagonal, signed deltas, negative UV, repeat, mirror and
clamp, plus all three replay poses. Pending CI. This is not an assertion
of full RDP texture pipeline equivalence: arbitrary TMEM/TLUT aliasing,
unknown bytes, other unsupported loads, coordinate-origin hardware
validation and distinct average/mid-texel modes remain limitations.
Mali performance and the exact current private ARM64 link remain required.
