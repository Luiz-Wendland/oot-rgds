# Native ABI migration (development)

Source reuse: oot-rgds-test a8f65104b4ad834b567edca7142f710671c4437d,
tools/oot-arm64-fixups.py and tools/elfmini.py. The original port already
used explicit Gfx address relocation records rather than widening Gfx.
This adapts those to the pinned 3DS donor and its low static ELF window
[0x20000000,0x40000000). The high native heap problem is separate.

Patch 0008 preserves 8-byte Gfx/Acmd, 40-byte S2DEX background and
24-byte texture descriptors; dynamic pointer operands reject overflow.
The full native source is preprocessed and marked file-scope Gfx pointer
initializers are lowered into a separate relocation section. Final ELF
processing checks every site, placeholder, static or segmented address,
and dynamic relocation overlap before writing a new non-executable file.
Unknown initializer shapes fail.

Patch 0009 adds a consistent 16-byte native SceneCmd stride, full-width
pointer initializers and correct little-endian scalar overlays. This is
not the 8-byte ROM SceneCmd. The cross-compiler/QEMU fixture verifies
native static relocations, scene commands and packet layouts; it rejects
out-of-range static and dynamic addresses.

Remaining blockers: pointer-bearing assets must be repacked with reference
symbol offsets, changed segment sizes and VROM addresses. The current
donor DMA map assumes original layouts and cannot safely copy expanded
LP64 records. This branch does not execute the full ELF. Other unreviewed
casts, heap placement, audio addresses, save layout, readbacks and actual
gameplay remain to be verified. No device performance claim.
