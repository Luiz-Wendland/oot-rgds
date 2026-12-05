# Private LP64 asset grouping

The donor uses a compiled-in VROM map; simply increasing sizeof(SceneCmd)
or a skeleton/room structure while copying its original ROM length is unsafe.

The repacker uses the pinned donor's preprocessed N64 spec, actual native
object manifest, and locally generated MIPS reference ELF. It groups
AArch64 relocatable asset objects in spec order with a partial link
(retaining real relocations, including the Gfx sidecar). Each group gets
an explicit section and start/end symbols. The gameplay_keep concatenated
blob is checked against the spec rather than guessed. No assets in CI.

It computes a new VROM range for expanded groups, using the original range
only when its size is unchanged. It generates private segment constants,
linker symbols and a native VROM map pointing to the grouped section start.
It records every missing or moved reference symbol and refuses missing
reference coverage. A second grouping pass requires identical layout after
recompiling against the new VROM constants.

This tool does not make changed partial-DMA offsets or literal segmented
addresses semantically correct automatically. Those must be reviewed.
A successful repack is not a valid gameplay or performance result.

Source: tools/oot-arm64-assets.py in oot-rgds-test at
a8f65104b4ad834b567edca7142f710671c4437d, adapted to the donor's compiled-in
assets rather than creating a new cartridge file.

## Build integration

The local build helper now runs the assets-only first pass, generates the
plan, and performs the final compile against the generated header. The
original VROM map is replaced by the generated native map, and group
objects are relinked with identical layout checks. The native DMA path
rejects retired original ranges, crossing ranges and partial reads in
changed groups. It does not pretend that an offset changed by widening
is a valid raw read. The output ELF remains non-executable until remaining
semantic and hardware checks are satisfied. `--stage assets` stops after
writing the private plan; `--stage elf` includes both passes.

## Final linked asset audit
After Gfx fixups and before exposing the private ELF, the build now checks
every grouped section and its linker start/end and member symbols against
the first-pass plan. It reads the actual AArch64 map/count/range table bytes
from the final ELF, checking each mapped pointer and retired range. A
mismatch rejects the output rather than leaving a nominally successful
link. This is structural verification, not a proof that all original
segmented offsets in game code are semantically correct.
