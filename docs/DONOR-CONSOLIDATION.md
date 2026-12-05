# OoT RG DS Plus consolidation (issue #2)

See [UNIFICATION-LEDGER.md](UNIFICATION-LEDGER.md) for the cross-repository
ref inventory, preservation proposals and selective reuse decisions.

The approved physical build is `da9d639` (`rgds-plus-playtest-da9d639`).
See [Approved baseline](APPROVED-BASELINE.md) for what worked and which
native paths and invariants the cleanup must protect.
The consolidation branch starts from `89f4da6`, which adds 640×480 and
`simple_ondemand` as defaults without rewriting existing settings. Panfrost
profiling remains diagnostic-only. Compare with the approved build before
promoting this branch.

The obsolete module-copy helper `tools/prepare_donor.py` was retired from
the active tree after checking tracked scripts and workflows for consumers.
Its old P0 worktree carried modules but never applied the full donor stack.
Use `tools/build_native.py` and the [native build runbook](NATIVE-BUILD.md).
The standalone P0 workflow was also retired from the active tree. Its
manifest, VROM and low-memory checks run through `tools/test-consolidation.sh`;
the integration workflow keeps the synthetic renderer captures. Automatic
CI on this tree targets the consolidation branch; the ARM64 census remains
a separate job with the real target headers.

## Donor inventory

Source: OoT-64-3DS-Port `2e5f586466b95fd64eb82914a1fc5e83e3de3f94`,
README sections Features, Status, Controls, Settings and Diagnostics.
This is a working inventory, not a claim that all matching code is dead.

| Donor feature or setting | RG DS disposition and evidence |
| --- | --- |
| Old/New timing, `frameskip`, `o3ds_sim`, `o3ds_layout`, `speed_rules`, `render_thread`, `overlap`, `audio_share`, `*_ab` | Do not carry over the 3DS console modes, CPU controls or A/B switches. The Linux frame clock has its own 20 Hz update and 20/30/60 schedules. Verify shared code guarded more broadly than `__3DS__` before trimming. |
| 400×240, `widescreen`, stereo slider, convergence, stereo tags and `aa` | No 400×240 or stereo in the RG DS settings. The stereo probes and convergence code are now restricted to `__3DS__`; Linux keeps the shared draw-record stride and writes zero in its unused stereo slot. The packed-vertex cache, guard-band clipping and shared 4:3 background logic still have native consumers. |
| `gpu_vtx`, `raw_vtx`, `raw_ratio`, `fastswitch`, `replay_copy` | 3DS PICA/Citro3D backend files are outside `Makefile.native`'s source census. Preserve the portable camera/model interpolation, source clip positions, vertex shading, clip/guard-band handling, and native GLES fixtures. The donor's legacy per-source replay scratch (`sRecClip`) was still allocated on Linux despite having only 3DS consumers; guarding it saves one 128 KiB heap allocation, with no claim of higher FPS. |
| Circle Pad, C-Stick, `cstick`, shoulder buttons, touch shortcuts | Keep the equivalent N64 actions and lower map/HUD via RG DS controls. Physical F1/F2 come from different devices. Do not migrate Nintendo key identifiers or `settings.txt` controls into native `options.txt`. |
| Top HUD, live lower map/items/health, pause pages and touch | Preserve the native 4:3 layout, per-save HUD lifetime, touch gates and canonical pause/preview targets. These features are portable even where the donor originally used `__3DS__` guards. |
| NDSP and `audio_margin` | NDSP backend does not build. `Port3ds_Audio*`, `Port3ds_PumpAudio` and related legacy names still link and serve the native PCM/microcode path; rename only after tracing both host and game objects. Preserve the native queue margin. |
| Profiler, `boot.log`, settings B, HOME menu, banner, CIA/3DSX, SD save paths | Keep useful regression traces and the RG DS launch log; drop Nintendo packaging and option paths from the supported product. Preserve native SRAM/backup behavior. The linked `Port3ds_GetDepth`/`RequestDepth` are native gameplay hooks, not PICA dependencies. |

The standalone GLES object-space and raw indexed palette renderers had
only fixture callers, including in the patched donor. They were linked
but never selected by gameplay. Their draw paths, shader variant,
uniform dispatch and per-program cache fields were removed; the direct
processed path remains available and the game still uses donor-generated
geometry and alternate clip positions for replay. The producer/consumer
boundary is still 13 floats per vertex; the replay upload already strips
the unused stereo float internally.

The four Agent 1 patches for CI/TLUT interpretation, fog and dither,
tile samplers, and texture rollover are now one renderer patch (`0045`).
Applying either full stack to the pinned donor produced the same Git
tree, `f8a0331b2cca7edb347ef7317fa1c7083e999087`, including new files.
The source commits (including `3ebdc44`, `ac87625`, `a066fb7` and
`5bc51b2`) remain in the integration history.

The adaptive split tuning and mutable shade settings have no Linux
writer; the only settings consumer is the 3DS frontend. The Linux
interpreter now builds with the same fine defaults (1.15 ratio, 10
pixels, three splits), and no longer exports the four settings globals
or the coarse-mode setter. The donor GLES pixel suite passed with those
defaults, including fog, culling and the actual interpolated poses.

## Pre-release package gate

The first-run UX should follow Shipwright's separation: the download ships
the runtime and preparation tools, and the player supplies the only game
input. Use OoT-RGDS's own native formats, not Shipwright's archive/engine.
`tools/prepare_rom.py PLAYER.z64 LOCAL-OUTPUT.z64` now normalizes the pinned
USA 1.0 ROM without a donor checkout, compiler or network. A private test
produced byte-for-byte the same image as the donor's decompression path.
The tool validates both digests and never overwrites an existing output.
This is a ROM-processing stage, not an installer: it does not yet generate
native VROM/inline payload bytes or wire them into normal startup. The
distribution tool must work using only ZIP + ROM in the supported
environment, including any interpreter or executable it needs.

Ship a ZIP with the RG DS executable or runtime, launcher, documentation,
and preparation tooling. The user supplies their own matching USA 1.0 ROM.
The package must not contain the ROM, extracted game textures/maps/audio,
save files, or generated payloads. The current internal ELF is **not** the
package executable: `Makefile.native` links `groups.rsp`; the final link
audit reports 1,004 groups of assets in that ELF. Packed, stripped or
renamed assets still count as assets.

The current asset plan has 1,004 VROM groups (~41 MiB) and 89 additional
objects (including soundfonts, animation and display-list data). During
regrouping, the latter now link into `.rgds_payload_non_vrom_assets` rather
than the executable's ordinary `.data`. The ELF audit requires that
section and its bounds when the plan lists those objects. This isolates
known asset inputs; it does not certify the remaining sections, debug
metadata or generated tables as suitable for redistribution.
Private build `950d166` passed the ARM64 link and VROM audit and reached
the visible N64 logo at tick 85 in QEMU, then exited normally. This checks
boot after the layout change, not full-game or clean-package behavior.

In particular, the donor also has ROM-generated `.inc.c` initializers
inside gameplay translation units: transitions (`z_fbdemo_circle.c`,
`z_fbdemo_triforce.c`, `z_fbdemo_wipe1.c`), actor effects, and
`z_file_nameset_data.c`. Copying just the objects named “code”, or simply
stripping the labeled ELF sections, would still risk shipping game data.
Patch `0053` marks 201 complete asset-backed initializers in the native
game source census for the `.rgds_payload_inline` section. Other generated
metadata and assets still need an audit against native compiler dependencies
before an executable or any archive can be considered clean.

Keep private builds as the parity reference. Design a separate distribution
path with a ROM-free runtime and a player-side preparation step for assets
and relocations. Reuse the checked VROM/asset plan and ELF audits as inputs;
prove that the payload stays out of the release, then test a clean install
using only the release ZIP plus the user's ROM. Review bundled dependency
licenses and notices before publishing. No issue #2 refactor or distribution
experiment replaces the approved build until it passes local regressions
and RG DS acceptance.

### Private code-input inventory

The payload section names alone miss inputs included by ordinary game
translation units. After a **fresh successful full native build**, get the
exact code-object list using the same worktree, makefile, plan and flags used to
link it:

    make -s -C "$WORK" -f "$NATIVE/Makefile.native" \
      CC="$BANANA_CC" OBJCOPY="$BANANA_OBJCOPY" \
      SDL_CFLAGS="$BANANA_SDL_CFLAGS" SDL_LIBS="$BANANA_SDL_LIBS" \
      RGDS_ASSET_PLAN="$WORK/build/rgds-native-plan" \
      native-code-object-manifest > "$WORK/build/code-objects.txt"
    python3 "$NATIVE/tools/native_payload_deps.py" --worktree "$WORK" \
      --manifest "$WORK/build/code-objects.txt" > "$WORK/build/code-payload-deps.json"

Keep this report local. It inventories non-system compiler dependencies
(`-MMD`), including extracted paths, included `.inc.c` initializers and
generated or asset inputs. A missing object or depfile exits nonzero; a stale
depfile naming a different output is rejected. The two explicitly generated
code objects now emit depfiles too; rebuild them if using an older tree
without the sidecars, or use the fresh worktree above. System headers,
linker-only inputs, embedded literals and content provenance are not certified
by this tool. Follow with linker and license review; this report is never a
clean-ELF attestation.

For the unstripped player link, repeat `native_payload_deps.py` with the
player's `code-objects.txt` and `--candidate "$PLAYER/runtime.fixed"`.
It joins extracted initializer dependency stems to their code-object
symbols and resolves each one in the candidate by symbol and file
scope. It exits nonzero for file-backed or unmapped initializers.
The current player link has **172 file-backed initializers totaling
130,468 bytes** across nine actor overlays, including the Ganondorf
lightning textures. The 1,006-region payload proof does not cover those
resident bytes. They must be moved into ROM-derived reservations while
preserving the overlays' initial-data snapshot and reset semantics.
This check does not classify generated headers, manual literals, other
linker inputs or redistribution rights.

### Private linker evidence

A successful native link writes a GNU ld map and a matching checksum record
beside the **unfixed** ELF. From the donor worktree, validate the pair before
reviewing it:

    sha256sum -c build/rgds-native/oot-rgds-native.unfixed.elf.link.sha256

Inspect the `LOAD` entries for response-file objects, linker-only scripts and
SDK inputs, and the section contributions for payload-backed data. In
particular, the generated `rom_symbols.ld` and `rgds_sample_offsets.ld` supply
addresses/offsets without appearing in any compiler depfile. Also distinguish
a linked SDK archive/member from a library that must be present at runtime
(check the fixed ELF's dynamic section separately). A failed link leaves no
checksum record; an older map alone is not evidence. If either sidecar is
missing, rebuild the raw ELF in the private worktree.

The map and checksum record are local diagnostics only. They do not cover
post-link fixups, prove the content of input objects, certify licenses, or
prove the distribution ELF clean. Never package the map or the private ELF.

## External native data: first ABI experiment

`tests/native-external-data.sh` builds a standalone AArch64 **runtime with
no payload input** and prepares synthetic data independently afterward.
The runtime reserves a page-aligned `NOLOAD`/NOBITS data region below 4 GiB.
The preparation step resolves both a native pointer within the data and a
native pointer back into this specific runtime. In a fresh directory, the
runtime loads exactly the data extent into the writable reservation,
makes the fixture page read-only, and checks both references in QEMU.
The test verifies the synthetic marker is present in the data but absent
from the runtime, then rejects missing, truncated, trailing and wrong-address
data. This is a feasibility test, not a stripping recipe or a ZIP candidate.

The actual port still has to determine which inputs construct the clean link
layout, preserve the linked VROM addresses and segmented commands, apply Gfx
fixups to the correct artifact, and assess what needs writable storage.
Production loading needs a versioned manifest tied to the exact runtime,
validated extents, authentic preparation inputs and checks of all relocations
before gameplay uses them. The fixture's absolute placement should not be
treated as a reusable device address without checking load segments and the
low-memory allocator. The test does not touch the existing private link.

### Stereo consumer check (pinned donor, before RG DS patches)

- `port/src/gfx/gfx_pc.c`: `stereo_conv()` returns zero off 3DS; the
  software convergence probe calls are gated by it. The non-3DS build
  can still expose probe storage symbols; their presence is not evidence
  that a per-triangle loop runs. The readers and resets are in
  `port/src/gfx3ds/gfx_3ds.c`, excluded from the native census.
- `gPortWidescreen`: the donor initializes it to zero; writes from
  `port/src/3ds_main.c` are excluded from the native census. The symbol
  has different consumers from the probe arrays: actor culling, the
  skybox/background path in `z_play.c` and renderer scissor/color-image
  eligibility. Check the patched sources and 4:3 regression fixtures
  before changing those branches. Do not remove the culling or
  background bookkeeping just because the Nintendo option is absent.

### Compare a proposed runtime reservation with the private link

After the existing private VROM audit passes and an **independent runtime
candidate exists**, compare the two unstripped AArch64 files locally:

    python3 tools/native_external_layout.py \
      --private-elf "$VERIFIED_PRIVATE_ELF" --runtime-elf "$RUNTIME_CANDIDATE" \
      --page-size "$TARGET_PAGE_SIZE"

Obtain the target page size with `getconf PAGESIZE` on the intended
environment; a QEMU host result is not a BananaOS measurement. The comparison
requires each known VROM, inline and non-VROM payload section to retain its
exact address, size and alignment as a zero-file-data reservation. It rejects
file-backed overlap, executable or read-only segments, GNU RELRO and ordinary
allocated data sharing a payload page. These constraints allow a future
loader to finish loading the region before protecting it. The allowed virtual
address window ends at `0x40000000`, before the existing low-memory arena's
first mapping attempt. The tool neither rewrites either ELF nor proves all
ROM-derived data was identified. A pass also does not prove that pointers
to runtime symbols have not moved, that Gfx fixups were applied, or that a
game can boot. Keep those as separate gates.

### Generate zero-only link inputs for an experiment

With a verified, unstripped **private** ELF, run these inside a private worktree:

    umask 077
    python3 tools/native_external_reserve.py --private-elf "$VERIFIED_PRIVATE_ELF" --format asm > reserve.s
    python3 tools/native_external_reserve.py --private-elf "$VERIFIED_PRIVATE_ELF" --format linker > reserve.ld
    "$BANANA_CC" -c reserve.s -o reserve.o

The outputs contain the reservation layout and exposed symbol metadata, not
the source data bytes. Link the experimental runtime with `reserve.o` and
`-Wl,-T,reserve.ld` **instead of**, not alongside, the inputs supplying those
definitions. Compare the resulting layout with the private ELF using the gate
above. These outputs are private working files, not distribution inputs.

A real developer build usually interleaves loadable data, including inline
sections inside code objects. Do not discard a whole code object to remove an
inline initializer. Split the marked declarations and independently audit
the resulting objects before replacing them. The reservation generator does
not convert internal references, reproduce Gfx fixups, export nondefault
symbol visibility, or supply the external data loader. A candidate with only
zero reservations must not be booted as if it were a game. The test deliberately
runs a tiny probe of the linker-created zero memory, not a game executable.

### Preserve code in objects with marked inline data

For an experiment, keep original private code objects unchanged. For a code
object that contains patch 0053's `.rgds_payload_inline`, create a separate
placeholder object:

    python3 tools/native_inline_reserve.py --objcopy "$BANANA_OBJCOPY" \
      --input "$PRIVATE_OBJECT" --output "$NEW_LOCAL_OBJECT"

This zeros the marked range, removes only the relocations whose **sites**
are in that range, and turns it into NOBITS. References from surviving code
to local/static declarations retain their symbols and offsets. The tool
compares all other allocated section bytes, flags and alignments; it does
not rewrite the original or overwrite an existing output. It intentionally
rejects objects with no marked section rather than silently implying they
have been audited. When using these objects in an experimental candidate,
pass `--inline-in-code-objects` to the reservation generator: the linker
fragment keeps the inline placement, but assembly does not provide a second
copy of the same inline section.

This is a local relink technique, not a release build: the compiler may have
copied constants to other sections or instructions. The private version
still owns the inline relocations and their target addresses, and the
post-link Gfx record handling still needs a separate verified path for
reserved sections. Do not put these objects or an unverified ELF in a ZIP.
The final geometry, code references and payload provenance must be verified
against a full independent build and a clean installation.

### Gfx words in code versus reserved payloads

Continue fixing the original private link with the existing `elf` command.
An experimental independent runtime whose data ranges are empty can be
checked without pretending that a NOBITS range has file bytes:

    python3 tools/native_gfx_fixups.py external-elf "$PRIVATE_RAW_ELF" \
      "$RAW_RUNTIME_CANDIDATE" "$FIXED_RUNTIME_CANDIDATE" --page-size "$TARGET_PAGE_SIZE"

Use the **raw** private ELF as the reference in this command, so all ordinary
zero-placeholder and relocation checks still run. The runtime's surviving
Gfx records must have the exact same site and value. Only records targeting
known, verified reservations may be absent; their words must come from the
**normally fixed** private data, not the raw link. The candidate gets only
fixups to file-backed words. If a site or value moved, stop instead of
rewriting the reference by hand. This is not a dynamic relocation loader,
does not produce a player-side payload and does not certify either artifact
as distributable. The normal private VROM and Gfx checks remain required.

### Prepare data from a private parity build (diagnostic only)

After the original private VROM audit passes, use a verified private raw
link and both versions of the runtime candidate:

    python3 tools/native_external_bundle.py prepare-private \
      --private-raw "$PRIVATE_RAW_ELF" --runtime-raw "$RAW_RUNTIME_CANDIDATE" \
      --runtime-fixed "$FIXED_RUNTIME_CANDIDATE" --page-size "$TARGET_PAGE_SIZE" \
      --private-output "$LOCAL_ONLY_DATA"

The command independently reapplies the graphics checks, rejects a runtime
that differs from that checked result, then writes the private **fixed**
payload bytes. The private format starts with an 8-byte magic/version,
little-endian page size and count (u32 each), and SHA-256 of the exact
fixed runtime. Each range record has the checked virtual address and
length (u64 each) and SHA-256 of the bytes. Data follow the table, without
padding between the ranges and in the same address order. The output is
mode 0600 and never replaces an existing file.

    python3 tools/native_external_bundle.py verify-private \
      --runtime-fixed "$FIXED_RUNTIME_CANDIDATE" --page-size "$TARGET_PAGE_SIZE" \
      --data "$LOCAL_ONLY_DATA"

This file contains user-private game data when produced from a real
build. Never upload or include it in a ZIP. Checksums detect corruption or
version mismatch; they do not authenticate untrusted input.
The QEMU test has a one-record fixture reader, not a production loader.
A real loader must match a trusted compiled reservation list and check
every range before use. Generating data directly from the player's
ROM, full payload provenance, normal launcher wiring and clean installation
are still separate blockers.

### Bounded native restore step

`port/native_external_load.c` implements only the bounded copy stage for
this experiment. The caller must supply the trusted linker-derived list
of writable, non-executable destination ranges and the exact runtime
identity. Calculate the bounded expected input size before allocating a
private staging buffer. Check the full staged buffer against a trusted
expected digest or equivalently authenticated bytes; comparing only a
self-reported checksum from the same file is not sufficient. No write
occurs when structure, ranges, identity or provenance fail.
Do this before any game thread reads the destinations. The caller remains
responsible for the verified page mappings and any post-load protection.

The original two-range QEMU fixture uses an independent trusted byte-for-byte
reference as its authentication callback. The player target now also uses
this copy stage during startup, as described below. Memory cost on physical
BananaOS and a full Zelda installation still need validation.

### Compile and verify the restore table

Generate a third file from the same private reference used for the
assembly and linker fragment:

    python3 tools/native_external_reserve.py --private-elf "$VERIFIED_PRIVATE_ELF" \
      --format table > reserve_table.c

The fragment defines a hidden alias at each range's actual linked start
and asserts the expected section length at link time. The C table uses
those aliases, not addresses read from an external data file. Compile it
with the runtime and check the linked file with
`native_external_layout.py --require-loader-table`: it decodes the actual
compiled pointer/size entries and count, comparing them with the checked
NOBITS sections. Run this before stripping or preparing local data.
A passing fixture does not demonstrate that the real private build has a
matching candidate, that the launcher can authenticate the data, or that
the normal game boot uses the new table.

### One local diagnostic relink target

The private and alternate links now use the same generated linker fragment
and range table (`tools/native_link_layout.py`). The payload follows native
and actor BSS at one aligned boundary, with each VROM section retaining its
own alignment. Overlay BSS section names stay intact for the game's
overlay reset logic. Gfx link records are non-allocated: they still
undergo the post-link audit, but their differing counts cannot shift
runtime addresses. The linker uses a 64 KiB maximum page size in both
links; the audit still takes the intended target's real page size.

From the existing private/patched donor worktree, use the exact same
toolchain, flags and plan as the verified private build. Set the actual
target page size rather than using the QEMU host's page size:

    make -C "$WORK" -f "$NATIVE/Makefile.native" \
      CC="$BANANA_CC" OBJCOPY="$BANANA_OBJCOPY" \
      SDL_CFLAGS="$BANANA_SDL_CFLAGS" SDL_LIBS="$BANANA_SDL_LIBS" \
      RGDS_ASSET_PLAN="$WORK/build/rgds-native-plan" \
      TARGET_PAGE_SIZE="$TARGET_PAGE_SIZE" native-external-diagnostic

This leaves the input objects and link intact when already current, and
creates a new mode-0700 diagnostic directory under the native build.
The target verifies the private map receipt, the exact raw/fixed ELF pair,
and the VROM audit first. It stages candidate code objects without adding the private grouped inputs, then
links the metadata-only reservations and compiled range table. A mismatch
in placement, permissions, symbols, graphics or data layout stops the
experiment. If the private layout itself interleaves adjacent code and
payload pages, establish a separately validated parity layout first;
do not weaken the checks.

Even on success, the files are local-only, the candidate has no startup
restore integration, and cannot be booted as a game. The automated Make
fixture exercises the actual target against synthetic VROM and Gfx objects
and deliberately performs no game boot. This is **not** the first-run
tool for users or a ZIP recipe.

### Player startup and preparation

`native-external-player` uses the same link and audits as the diagnostic
target, but enables startup restoration and leaves a zeroed trust record.
That executable refuses to start the game until it is sealed. Once
reconstruction is complete, developer-only `tools/native_seal_boot.py`
checks all reservations against the private link, compares each recipe
digest to the private linked bytes, and regenerates every destination
from the ROM before sealing. It writes a stripped executable and emits
the recipe bound to that executable. The runtime identity in `RGDSXP1`
is the SHA-256 of the pre-seal ELF; the recipe also holds the hash of the
actual sealed ELF. This avoids a circular executable/bundle checksum.

On the player side `prepare_rom.py` normalizes the ROM and
`prepare_native.py` produces `external-data.bin` using the same
`RGDSXP1` format. It checks the complete set of real ELF reservations,
not just the recipe's self-reported status, and verifies the expected
whole-bundle digest before publishing the file. The final rename uses a
same-directory temporary instead of a hard link, so a Ports filesystem
need not support hard links. Startup checks the exact size, kernel page
size, range table, identity and trusted full digest before any payload is
copied or the game is initialized.

Synthetic ARM64/QEMU tests exercised sealing, preparation and startup
restoration, as well as missing, forged, incomplete and mismatched inputs.
The full OoT player target linked with all 1,006 reservations and refused
startup with its unsealed trust record. This is the expected behavior
until the complete recipe can be produced.

The official [RG DS Plus BananaOS 0.6.0 update](https://github.com/JorreFog/BananaLinux/releases/tag/v0.6.0)
includes Python 3.14.5. Using its checksum-verified SquashFS userspace in
QEMU, the standard-library imports and ROM normalization passed. The
same interpreter generated a bundle with two real verified cartridge
regions, and a stripped ARM64 boot fixture rejected a missing bundle
and accepted the locally generated one. Missing recipe rows also failed
before producing an output. This test used the released firmware userspace;
the physical Ports filesystem and the full installer still require
validation on BananaOS. The checksum-verified RG DS Plus 0.6.0 kernel
image encodes 4 KiB pages in its decompressed ARM64 boot header; the
loader independently checks the running kernel before restoring data.

With the complete recipe, the same BananaOS Python prepared the
43,782,672-byte bundle from a retail ROM in an isolated test directory.
The 5,254,792-byte sealed game executable restored all 1,006 ranges
and showed the Nintendo 64 logo at tick 85 in the separate Debian ARM64
QEMU guest. The interrupt ended the game with status 0 before the
scheduled title capture. This run did not test physical hardware,
save creation through File Select, or a ZIP installation.

The `tools/run-oot-banana.sh` Ports entry point uses
`oot-rgds-plus/baserom.z64` as the only player-supplied file. It creates
the decompressed ROM and authenticated payload in the isolated game
data directory and retains them for later boots. It uses the approved
`simple_ondemand` governor only while running the game.
Starting it from a fresh directory in Debian ARM64 QEMU regenerated
both files and the executable restored all 1,006 ranges. Debian was
then rejected by the native physical-platform admission path, as
expected. The later desktop save-select check runs separately.

The candidate ZIP builder is stricter than first-run preparation: its package
audit requires exactly 1,006 NOBITS reservations, 173 restored resident
overlay spans in both the ELF table and recipe, and the generated
`overlay_provenance` record. That record pins the donor, private MIPS reference,
unsealed runtime, and linked-initializer audit. The audit's full per-symbol
object scope, overlay section, address, size and source inventory is checked
against the unsealed ELF during sealing. The restore table carries the audit
digest and a digest of the complete overlay recipe; the recipe then carries
the final sealed-ELF digest. Each span must have a ROM reconstruction operation
and linked-byte digest. The pack gate therefore
rejects the earlier 1,006/0 recipe even though its reservation rows are
otherwise complete. ROM-free fixtures reject omission of any one of these
three counts. The ARM64 seal fixture covers rejection of a same-size symbol swap,
duplicate/overlapping spans, missing or rehashed-but-incomplete inventory,
wrong-build runtime, changed address/size/range hash, and nonzero resident
bytes. This is distribution-inventory/provenance evidence, not a
redistribution-license approval or a replacement for regenerating the data
from the player's ROM.

The distribution baseline is `contracts/native-overlay-baseline.json`, derived
from the independently retained `/tmp/opencode/oot-p0-reseal.en4Yfc/audit.json`
and its matching known-good recipe/ELF evidence. It pins the exact 173
initializer identities (object/logical scope, symbol, source, overlay section
and size), their addresses against the audit's unsealed-ELF SHA-256, the
compiler `.comment`, donor revision, and 1,006 base reservation names,
addresses and sizes. Its SHA-256 is pinned in
`tools/native_overlay_gate.py`; an inventory/build change requires an explicit
reviewed baseline and pin update, never regeneration by the ZIP builder.

### Real-game validation and next gate

At `33e9a75`, steps 1 and 2 below passed through the visible N64 logo
at tick 85 ([QEMU record](PRIVATE-DESKTOP-BOOT.md#software-rendered-boot-at-33e9a75)).
The first real diagnostic relink, at an experimental 4 KiB page size,
verified the private linker receipt, 71,060 Gfx fixup records and all
1,004 VROM groups. GNU ld then rejected the alternate link: the fixed
inline reservation overlapped `.bss`, and VROM reservations overlapped
actor overlay BSS sections. That link relied on orphan placement;
differing inputs let ordinary sections move in the alternate link.

With the shared layout, both real links passed the VROM audit (1,004
groups and 51,114 member symbols), and all 1,006 known payload sections
passed the 64 KiB layout/restore-table checks. The alternate ELF kept 178
valid file-backed Gfx records; 70,882 records target the external payload.
The unstripped files were 128,022,024 and 56,585,464 bytes, respectively.
These are ELF file sizes, not measured RAM. After restoration the
alternate ELF still needs the payload in memory. Neither the diagnostic
blob nor the alternate ELF is cleared for shipment.

The compiler dependency inventory found 514 of 716 code objects with at
least one extracted, inline or generated dependency to classify. That
count does not mean all 514 embed proprietary bytes. Independent
reconstruction from the player's ROM and an audit of the remaining
allocatable bytes are still required. Review redistribution rights
separately: the donor's `THIRD_PARTY_NOTICES.md` identifies upstream
code included in this runtime whose upstreams carry no license file.
The official 0.6.0 RG DS Plus image encodes 4 KiB pages. This has not
been checked against `sysconf` on the physical handheld.

The current plan reports 719 of 1,004 groups with different VROM
layout. The other 285 have matching member layout, which is not proof
of byte identity: endian conversion and pointer fixups can still change
them. Use explicit, versioned source ranges and format-aware transforms
when reconstructing from the ROM; compare whole regenerated ranges
against the private, normally fixed reference. Plain VROM slicing and
an unmatched-byte fallback are insufficient.

### Reconstruction directly from the player ROM

`tools/native_rom_recipe.py inventory` compares the pinned MIPS symbol and
VROM ranges with the verified private ARM64 link. A recipe uses only
offsets, lengths, in-place endian conversion widths and expected hashes.
For Gfx words, it can also rebase a pointer to the same named symbol
within its group. The original pointer must match the pinned MIPS
symbol in the ROM and the new pointer must match a checked record from
the audited ARM64 Gfx link; the recipe stores only offsets for this step.
An interior pointer also requires matching symbol sizes and the same byte
addend on both sides. Vertex arrays from pinned object XML descriptors
swap only their six 16-bit fields per vertex, keeping the four color or
normal bytes unchanged. A vertex descriptor must agree with the offset
and size of the same original ELF symbol.
It can move a symbol within its output group, but cannot search unrelated
parts of the ROM for bytes or carry unmatched literals. Each generated
range is reconstructed and compared to its full linked digest; unresolved
ranges are recorded separately. These are private audit recipes until
their metadata and the remaining code bytes are reviewed.

The current recipe recovers **all 1,006** known ranges
(43,734,336 bytes). All 1,006 were regenerated in a
fresh directory using only the USA 1.0 ROM, the audit recipe and the
Python standard library, with each full-range digest matching the
verified ARM64 link. The recovered ranges include `title_static`,
`link_home_scene`, `link_home_room_0` and all three `spot04` rooms. Room reconstruction widens the
command payload and alternate-header pointers, and handles the single-image
room shape, normal/cullable bounds, display lists and typed fused vertices
where the transformed bytes match the private reference. A one-past room
entry pointer must follow from the original count and both entry strides.
Scene data also reconstructs typed lighting, collision headers and camera
records. Room-list entries map the original VROM span to its matching
room span in the checked native plan. All 489 scene and room ranges now
match, including the outdoor `spot04_scene`. The separate
`object_spot04_objects` group also matches. Object collision headers use
the pinned XML type and offset; the camera array is identified through
the original header's segmented pointer and the corresponding MIPS symbol.

The Gfx resolver now handles pointers across asset groups. It requires the
original segmented value and the audited ARM64 Gfx value to identify the
same symbol and addend in the two layouts. An interior reference also
requires matching symbol sizes. The current recipe includes 9,842
external Gfx relocations in complete ranges. This includes references
to runtime data such as `gIdentityMtx`: a ROM/MIPS mismatch is allowed
only at a Gfx pointer site when the retail config, MIPS symbol and
audited ARM64 fixup all identify the same variable. The model converter takes exact types and
offsets from the pinned object XML and applies the N64/LP64 field layouts
for standard and LOD limbs, skeletons, limb tables and animation headers.
For tables and limbs generated by the extractor, a typed skeleton's
original pointer and limb count identify the table; its entries identify
the individual limb symbols.
The USA 1.0 XML version selector supplies the applicable types and
offsets. When an offset follows the extractor cursor, the named symbol
in the MIPS link identifies the source span, which must match the ROM
before conversion. Curve animation knots preserve their mixed integer
and float fields. Player animation headers contribute 573 verified
64-bit cross-region pointers to their frame data.
Legacy limbs preserve their float and short fields as well as sibling
and child pointers. Horse skin data follows the typed limb pointer into
animated data, then uses the original counts and symbol extents for the
modification, vertex and transform arrays.

#### Complete coverage inventory

Run the `inventory` command with `--coverage "$PRIVATE_REPORT"` and
`--grouped-objects "$WORK/build/rgds-native/grouped"` to write a private
JSON report distinct from the reconstruction recipe. It lists every
section, alignment, status and relocation classes; for pending groups it
records each known member's source/target extent, simple endian match,
layout change, missing source symbol, ROM mismatch or remaining typed
transformation. Generated names are format hints, not authoritative types.
The two aggregate payloads also list their linked symbols; the non-VROM
payload retains its list of input objects for audio, object and data tracing.

| Family | Verified | Pending |
| --- | ---: | ---: |
| Scenes, rooms and collision | 489 | 0 |
| Objects, models and animation | 370 | 0 |
| Textures and materials | 126 | 0 |
| Messages and fonts | 7 | 0 |
| Other VROM | 12 | 0 |
| Inline initializers | 1 | 0 |
| Mixed non-VROM, including audio | 1 | 0 |
| **Total** | **1,006** | **0** |

Item icons and the Nintendo logo now use the USA 1.0 config's exact XML
descriptors; the icon extractor's named padding is accepted only if the
original ROM, original link and native link all agree that it is zero.
Map select uses a ROM-only translation of its pinned F3DEX command
subset into the linked F3DEX2 encoding. Its pointers still pass the
same Gfx relocation audit. All VROM groups now match. The inline and non-VROM sections have 8- and 16-byte
alignment, respectively. The mixed non-VROM objects carry 6,849
`R_AARCH64_ABS64` relocations. This count excludes inline relocations,
which need to be traced from the compiler units.

#### Coverage of aggregate sections

- **Inline:** all 168,272 bytes, including 175 initializers and 24 zero
  padding bytes. The developer
  audit reads the pinned USA 1.0 YAML and XML. The marked declaration
  identifies the extracted resource, the XML/config identify its original
  ROM offset, and the native ELF `STT_FILE` scope distinguishes repeated
  static names. Where no descriptor matches, a unique MIPS symbol is
  usable only if its original bytes agree with the ROM. Inline
  display lists use 159 relocations checked against both the linked
  Gfx records and the original virtual address of their target, including
  targets in other asset groups. The two inline collision headers locate
  their arrays through the original pointers and contribute eight
  relocated fields. The shadow material points to a zero-initialized
  overlay buffer that the game fills at runtime. PyYAML is needed only
  for developer-side coverage.
- **Non-VROM audio:** 162,128 distinct bytes across 3,717 soundfont symbol
  records in 38 fonts. Reused the donor's verified audio offset/size
  inventory and source/target soundfont schemas. Drum pointers preserve
  array indices across the N64 and ARM64 strides; book and loop aliases
  count only once by byte. The `Audiobank`, `Audioseq` and `Audiotable`
  ROM spans also matched the pinned MIPS build byte for byte (5,032,880
  raw ROM bytes, excluded from the native payload count). The common
  recipe handles soundfont record shapes and deduplicates the identical
  writes from aliased loop and book headers. The 51 non-audio input
  objects map to 12 original MIPS sections and reuse the VROM object
  converters. The combined 415,584-byte range matches, including all
  zero gaps.

The audit retains source/destination offsets, transform types,
relocation metadata and hashes. The player recipe carries the
operations for both aggregates in the same format as VROM. Whole
payload reconstruction is verified independently of the private
inputs; the sealed full-game boot and installation are separate tests.

`extract-range` needs only the recipe, an exact USA 1.0 ROM and Python's
standard library. In an isolated directory it regenerated the 2,515,856
bytes of `link_animetion` byte-for-byte without the donor, SDK, compiler,
or private ELF. The same isolated procedure reconstructed all 163,184
bytes of `link_home_room_0` and 7,424 bytes of `link_home_scene` with
the expected SHA-256. Use `prepare_native.py` with the complete recipe
bound to a sealed player executable to produce the authenticated boot payload.

### ELF comparison

These are measurements of the linked ARM64 files with the same Bootlin
`strip --strip-all` command. The reservations-only file is still private.

| Link | Stripped bytes | `PT_LOAD` count | Sum of `PT_LOAD.p_memsz` |
| --- | ---: | ---: | ---: |
| Private `33e9a75` | 50,052,112 | 2 | 57,589,578 bytes |
| Private `c276449` | 50,128,768 | 3 | 56,379,586 bytes |
| Alternate `c276449` | 5,254,728 | 2 | 56,389,820 bytes |

The alternate makes the payload unbacked by the ELF file; it still
reserves address space for those bytes and must populate them at boot.
Those segment sums exclude page rounding, shared libraries, heaps and
GPU memory. Direct `DT_NEEDED` entries were unchanged: SDL2, libm, libc
and the AArch64 loader. The GLES renderer's static `s` object decreased
from 554,400 to 472,464 bytes (81,936 bytes); this measures static storage,
not sampled RSS or GPU usage.

One matched QEMU/llvmpipe session per private ELF, at 320×240 and
20 Hz, measured guest process RSS at the same logic ticks:

| Sample | Private `33e9a75` | Private `c276449` |
| --- | ---: | ---: |
| RSS after creating File 1, tick 900 | 261,432 KiB | 250,792 KiB |
| RSS inside Link's house after reopening, tick 1400 | 266,412 KiB | 266,380 KiB |
| Process start to graph entry, first launch | 1.000 s | 1.081 s |
| Process start to graph entry, reopen | 0.987 s | 0.913 s |

These samples include llvmpipe, and were not repeated across cold boots.
They do not show a material RSS change in the house, a startup improvement,
or the memory/FPS behavior on the RG DS.

Use the same patched donor checkout, ROM revision, SDK and VROM plan for
both links. Keep the approved `da9d639` installation untouched.

1. Run the normal private `native-elf` first. Stop at the first build,
   group-alignment, fixup or VROM failure; the alternate target cannot
   establish parity without a valid private reference. Record the
   consolidation SHA, failing stage and first diagnostic, not
   files from the private build.
2. Boot that same ELF in an isolated QEMU data directory using
   [the private desktop procedure](PRIVATE-DESKTOP-BOOT.md).
   Record the last observed state: 3D logo, title, save selection,
   or Kokiri. A frame at tick 85 does not establish the later states.
3. Then run `native-external-diagnostic` using the BananaOS page size.
   Report the first failed stage separately from game boot. A page
   collision calls for a new, independently verified private layout;
   a Gfx mismatch calls for identifying the moved site or target.
   Neither is a reason to relax the audit.
4. Keep the ZIP gated: success in step 3 only validates a diagnostic
   relink from private build inputs. Still required: audited file
   contents and licenses, startup restoration, preparation directly
   from a matching player-supplied ROM, and a fresh installation
   test with no developer-generated payload or cache. Check physical
   two-screen output, touch, audible audio and frame pacing on the
   RG DS separately from QEMU.

For issue #2, report each stage's result or mark it untested. Publish
code and sanitized diagnostics only; keep ELF, ROM, maps, generated
data, saves and captures private.
