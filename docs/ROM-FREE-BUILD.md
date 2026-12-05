# ROM-free compilation (separate development branch)

Goal: build the AArch64 player and eventually an audited distribution ZIP
using public source, reviewed structural contracts and BananaOS SDK only.
No ROM, extracted assets, private repo credentials, MIPS ELF or old private
ARM64 ELF in the final ordinary build. The player supplies USA 1.0 on first
launch; existing ROM normalization and runtime reconstruction are retained.
Do not change or weaken the P0/P1 private build or provenance gates.

## Actual dependency chain

* Makefile.native native-external-player depends on the full native ELF.
  The reference provides absolute symbol/layout information and Gfx fixup
  evidence. That is not an independent build.
* Last documented partial census: 322/718 units compiled, 396 blocked on
  generated input; not a full game link.
* Audio tables use public scalar bank/sequence/font offsets and sizes, but
  also generated table headers. Sample-level Off labels are a separate
  missing inventory; public table offsets must not be used as sample offsets.
* Generated asset declaration headers, inline data includes, message tables
  and source-level type/array bounds must be handled explicitly. Do not
  invent declarations, values, empty arrays or unresolved-symbol stubs.
* LP64 VROM plan, symbols, group lengths/alignments and Gfx relocation sites
  need a reviewed structural contract; generated assets or extracted private
  binaries are not an acceptable substitute.
* 1006 base reservations + 173 overlay initializers were the prior audited
  inventory, not authority to fabricate an updated layout. Inline payload
  and overlay data must be externally reconstructed, not left in code.
* Existing sealing verifies private/reference byte parity and binds the exact
  runtime/recipe. A source-only seal requires an independently reviewed
  contract and first-boot validation of actual reconstruction; keep release
  disabled until parity, provenance, boot and physical tests pass.

## Implemented foundation

`make -f /path/to/Makefile.native native-romfree-inputs` in the pinned
public donor emits the 153 audio offset/size pairs by reading two tracked
symbol files at the exact donor commit. It validates all entries against
public segment boundaries, and never asks for a MIPS reference.

`native_external_reserve.py --layout reviewed-layout.json --format asm`
can generate a relocatable NOBITS reservation object independently of a
private ELF. The JSON contains only strictly checked section and symbol
layout, no payload, no paths or directives. A local maintainer can export
the structural descriptor with `--private-elf ... --format json` for
independent review. Do not publish an unreviewed real descriptor or carry
the private reference into ordinary builds. Fixed-address linker/table
outputs remain diagnostics; the full source-only build will use symbolic
placement and the current link-generated table. Existing private entry
points still work. The CI uses a synthetic AArch64 reference only in a
layout-equivalence test, then links from metadata with no ROM or private
game. This proves the mechanism, not a game build.

## Remaining implementation

1. Generate accurate public declaration-only asset headers from pinned
   source/XML where sufficient; explicitly inventory missing layout/type
   facts and move ROM-derived inline data, text and audio entries to
   runtime reconstruction. Compile all real game units without generated
   content; no skipped TUs or stubbed gameplay.
2. Replace the private asset plan and reference-link dependency with the
   reviewed, versioned LP64 contract and real symbolic reservations.
   Derive code Gfx fixups from the new link itself; verify symbol identities,
   section bounds and loader table. No --no-undefined bypass.
3. Bind runtime recipe and verify every reconstructed byte using the local
   user's ROM; independently compare against the existing private reference
   in a controlled acceptance test (not an input to ordinary builds).
   Run archive audit and clean first boot; only then allow ZIP publication.

Do not call the foundation a ROM-free game build. No game ELF or ZIP is
produced by this first stage. No hardware performance or release claim.

## Integrated P0 + P1 gate (before P2)

The branch feat/romfree-build is a direct descendant of unified candidate
f6ff870d6de2c6f3a34c9cdeda821af6729440d9 and P1.6
a37f892b3a7c113529542c3b16d1084d030df4d2. No parallel feature fork or
merge of the same changes is necessary. Keep this as the integrated
development candidate until the following gates are satisfied; do not
advance P2 or publish a package on a green partial CI.

Observed source-only input CI 47467186322 passed the 153 audio pairs
and the AArch64 metadata-only synthetic reservation link. Exact P1.6
runs 47466797090, 47466796984 and 47466797008 passed. The latest census
still has 322/718 compiled, 396 generated-input blockers, and 1656
unresolved partial references outside three linker-script names. The
paired synthetic performance run reports equal uploads and state calls
in all three cases; point record p95 0.036 -> 0.034 ms, filter
0.035 -> 0.032 ms, churn 0.119 -> 0.136 ms, on the shared Mesa host
only. No device performance inference. Private full-link run
47465911281 is separate and cannot prove independent compilation.

This branch now automatically runs integrated host and donor visual
regressions and the ROM-free census with public audio constants. A
new observed-blocker inventory groups actual compiler missing includes
and matches possible XML sources. It deliberately does not fabricate
headers: e.g. the donor extractor enables explicit display-list lengths,
which cannot always be derived from XML offsets. Subsequent compilation
will expose transitive blockers. Metadata extraction from a controlled
reference may be used once for independently reviewed, non-content
structural facts; the ordinary build must never fetch or consume a
private ROM, private ELF, generated asset data or private repository.

Required acceptance, all on the exact integrated revision:
- All real game/host TUs compile, no ignored missing includes or stubs.
  Strict census success is necessary, never sufficient.
- Complete --no-undefined ARM64 external-player link with pinned target
  SDL/Bootlin ABI, independent of private inputs; verify relocations,
  reservations, all inline/overlay initializers and loader table.
- Clean CI generates code-only ELF and audited ZIP with no ROM or
  proprietary payload. No public release before rights review.
- Clean first-run preparation with player-supplied verified USA 1.0
  produces the complete native data, matching independent reference
  evidence and retaining the existing P0 boot/cache/reset/save guards.
  Test corrupted ROM and cache, interrupted extraction, repeat boot.
- Integrated P1 visual regressions, three genuine poses, both screens
  and touch, physical boot/save/Kokiri, audio and actual frame cadence.
  No QEMU, no driver replacement, no hardware FPS claim from host CI.

Until these are satisfied the ROM-free build is incomplete, P2 stays
on hold, and the previous approved installation remains untouched.

## Generated interface contract (next actual implementation)

The new integrated census (47467414672) compiled 323/718, 395 blocked,
237 distinct first missing includes; 365 blocked TUs have matching
public XML descriptors. The pinned extractor explicitly generates
display-list lengths and skeleton enum ordering from the real data, so
a declaration from an XML name alone can be wrong. The one-time
reference export uses the actual generated interfaces and a strict
structured grammar: only include paths, extern types/names/bounds,
scalar dimensions, and implicit ordinal enums. It drops comments,
rejects whole unknown headers, never copies an initializer, asset data
fragment, text, sound, ROM or binary. It emits candidate metadata and
a rejection report for review. Ordinary compilation uses only the
reviewed contract (contracts/romfree-declarations.json) and never calls
the reference exporter. Census --header-contract materializes in a
temporary include directory after normal source paths. The synthetic
roundtrip fixture verifies rejection of payload and path injection.
The real contract is not yet approved; inline assets, text/audio
metadata, VROM layout, final link and packaging remain open.

## Public audio file sizes and relocatable VROM contract

The pinned donor's tools/audio/afile_sizes.c explicitly documents that
the section size is the corresponding _Size symbol. Derive the 109
sequence and 38 soundfont size macros and the exact object counts from
the already checked public inventory, preserving aliases by excluding
sequences without their own symbols. These are retail sizes (not LP64
decoded font allocations). The public-input census now supplies both
headers used by session_init.c. Compare against generated reference
headers in the one-time metadata review before approving a release.

A structural VROM contract can now generate the complete native segment
constants, native VROM map and symbolic NOBITS asset reservations without
a private link. Export a reference projection only from a real audited
private ELF and verified plan; validate the exact group/object manifest,
original public VROM boundaries, relocation policy, group extents,
symbol bounds and loader inventory. Historical reference VAs are not
used to place the new link. The synthetic fixture cross-links actual
AArch64 NOBITS sections, uses the production layout and loader table,
checks all VROM rows and rejects inconsistent descriptors. The real
contract is not yet installed/approved; full build, inline/overlay
reconstruction, Gfx fixups and sealing remain separate gates.

Initial header bootstrap 47467775745 produced 445 accepted declaration
headers and 499 rejected headers (489 scene, 9 overlay, 1 player animation).
The rejection inventory is retained, not treated as a success. The donor's
CDataArrayNamedLengthResource emits LENGTH_<symbol> and its
PlayerAnimationDataResource emits FRAMECOUNT_<symbol> with a specific
PLAYER_LIMB_MAX array bound. Accept precisely these scalar and structural
forms, preserving the declaration-only grammar. Overlay static definitions
are not transformed into externs or invented storage. The generator also
accepts a bounded gzip-compressed tracked contract to avoid a huge JSON
blob. This is source metadata, not a generated game data cache.

### Partial real declaration contract installed

The initial 445 accepted headers contain 25,424 extern declarations,
16,034 scalar dimensions, 1,103 includes and 182 ordinal enum records.
The artifact hash and private job identity were independently checked;
no initializer, raw payload or ROM data is included. Install only the
accepted structural records in the private source branch, as a partial
compilation candidate, with the original rejected count explicitly
recorded. The checked-in compressed metadata and provenance manifest
are sufficient for normal CI to regenerate those interfaces without
contacting the private input repository. CI verifies compressed and
uncompressed hashes before census. The contract is not a complete
ABI/layout or release approval. A new reference bootstrap is running
(47468317946) to recover additional scene/animation interfaces and the
real VROM/reservation contract and independently compare audio sizes.

## Closing remaining table dependencies

Run 47468386143 confirmed 659/718 (91.8%), 59 blocked units and 56 distinct
first missing includes. The 445-header contract removed 336 actual compile
blockers. The remaining message and audio table headers are now generated
from a dedicated scalar contract. The one-time reference exporter reads
only the original audio table entries and message ID/type/position metadata
at pinned donor table locations, checks original audio offsets/sizes against
public symbols, and emits no text/audio payload. The ordinary consumer uses
only reviewed JSON, preserving donor DEFINE_MESSAGE variants and table order.
The VROM contract also provides the actual message spans for the existing
native message loader. Neither path invents message sizes or payloads.
Synthetic table fixtures cover aliases, split language metadata and
rejection. This is not a complete player link or release approval.

Scalar contract run 47469514193 succeeded: 7 banks, 38 fonts, 2087 JPN,
2115 NES and 48 staff message IDs. The reference exporter matched public
audio offsets/sizes and the regenerated four headers passed its schema
validation. The transferred artifact consists only of bounded integer
records and pinned donor identity. Its exact hash and provenance are
checked in the ordinary source-only CI. Gameplay and runtime byte parity
remain unapproved.

## Real VROM contract and expanded declaration inventory

Reference bootstrap 47468317946 succeeded. Its full private P1.5 link
was verified, and independent P0 review is still required for release.
The exported structural projection contains 1004 VROM groups, 1006
reservation sections and 57150 symbol records. It contains no payload
bytes, recipe or executable. The expanded declaration contract has 907
headers (41114 extern declarations, 25368 dimensions, 3242 includes,
182 ordinal enums); 37 headers remain rejected, 28 room headers and
9 static overlay interfaces. Every transferred compressed and raw hash
was verified against the originating private artifact; source-only CI
now validates them, uses actual VROM constants and generates actual
message spans. The last scalar-only census was 663/718 (92.3%), 55
blocked. New coverage must be measured. Ordinary compilation never
fetches from the private input repo. The structural metadata alone is
not approval of a playable ELF, runtime reconstruction or ZIP.

## Compiler-measured inline and generated overlay storage

The remaining marked inline and whole overlay includes now have a source-only
reservation pipeline. The one-time private reference probe compiles only
these affected game TUs with the actual donor flags, records sizeof,
__alignof__, element count, binding, section and object-relative storage
positions, and exports strictly typed structural records only. It does not
export the preprocessed TU, original initializer, ELF or any payload bytes.
The normal build rewrites only exact source occurrences identified by a
source hash into external typed declarations backed by assembler storage;
local symbols retain local ELF binding. This deliberately prevents constant
folding of dummy zero asset values into game code. Inline section extents,
relative symbol positions and alignment are preserved. Whole generated
overlays use writable file-backed zero storage or original BSS, preserving
the existing P0 overlay restore path. The fixture cross-compiles and proves
that the code still references the reserved storage, and the original
initializer bytes are absent. Real probe/contract integration and full
link/restore/first boot are still required; this is not a playable build.

## Actual independent ARM64 player link target

The complete native-romfree-player target is separate from native-elf
and native-external-player. It uses a fresh object directory, requires
all four checked structural contracts, applies the actual production
patches, uses the pinned BananaOS 0.6.0 / Bootlin SDK, compiles every real
code object (including VROM map and build stamp), verifies all measured
inline and overlay storage is zero, stages inline NOBITS, links all
symbolic reservations and uses --no-undefined. It never invokes the
private MIPS build, native-assets, reference ELF, ROM or generated assets.
The full-link auditor verifies actual sections, VROM rows, loader table,
code Gfx relocations and the unsealed boot trust marker. The workflow
triggers on the real payload contract installation and can be dispatched
for a later exact revision. Only a sanitized link report is uploaded.
The successful link, when observed, does not approve runtime recipe
rebinding, sealing, distribution or hardware tests. The P0 guard stays
in force. No ZIP is published from this workflow.

Census 47470231614 with real VROM, 907 declarations and scalar tables
compiled 682/718 (95.0%), with 36 generated-input blockers. The storage
fixture passed on AArch64 objects. The first real storage probe rejected
En_Mag's generated C include, which exists exclusively inside the pinned
PLATFORM_IQUE conditional and is not extracted for USA 1.0. Filter only
that inactive block; an active missing overlay still fails. The real
retail TU remains in the census. Private targets are disabled in ROM-free
mode.

The independent Make target's shell variables are escaped for GNU make. CI now also links the complete real VROM reservation inventory against the actual donor spec and loader table, checks relocation of the whole layout and dry-runs the production make recipe. This isolated link is a layout check, not gameplay code or package approval.

The ordinary source-only link now also checks the measured file-backed overlay identity inventory against the existing independently pinned P0 baseline (173 owner/symbol/section/size records). This is a shape-only comparison; it does not modify the approved baseline or waive the exact-address, provenance, ROM reconstruction, and independent sealing checks. The 682-unit partial link's 8668 unresolved names included 8447 exact names in the real reservation contract; remaining names include the missing actor/effect TUs, generated linker objects and target libraries. Only the complete --no-undefined link can prove closure.

The targeted reference probe found that Elf_Msg and Elf_Msg2 have no active shape section in the production configuration. The donor puts every marked definition in those two TUs inside #if DEBUG_ASSETS, which is inactive for USA 1.0. Both TUs remain in the actual game compilation. Only their unused debug-only storage is excluded from the reference probe, with a checked guard for every marked initializer. Discovery now requires exactly the 36 observed blocked source TUs and nine whole overlay includes; the targeted reference compiler reports all sanitized TU failures together instead of aborting on the first.

## Real compiler storage contract integrated

The one-time targeted private reference bootstrap 47471372634 passed all
36 affected production TUs (175 marked inline objects and 173 file-backed
objects in the nine generated overlay includes). The exported gzip JSON
contains only source identity hashes, types, element counts, alignment,
section names, symbol names, relative offsets and storage extents; no asset
initializers or code objects. The tracked contract and provenance are bound
to the originating artifact hashes. Source-only census checks the exact
independently audited P0 overlay shape inventory. Inserting the real
contract also triggers the complete BananaOS ARM64 source-only player link
using all four structural contracts. No private input repository checkout
or ROM is available in this workflow. The actual link and first-run
reconstruction/packaging gates still require validation; no release claim.

## Complete source-only link confirmed; portable reconstruction

Exact source revision 3cd5f36d2cbecfbac3bf404df364aed6aa925473 passed
CI 47471601104: 720 real code objects, 175 inline objects, 173 overlay
spans, 1006 base reservations, full no-undefined ARM64 link and code
Gfx fixups. Runtime SHA-256 945e3a9a924187a22b53f719a23ba9e2ad025e3ef603150413d8fd934099cd56.
Census 47471601017 independently passed 718/718 TUs with zero blockers.
No private repo, ROM, reference ELF or generated asset bytes were used.

Packaging now needs a relocatable reconstruction contract. The reference
exporter re-verifies each of the 1179 ROM reconstruction rows against
its original full linked bytes and the independently pinned overlay
identity/source inventory, projects only structural operations, digests
and symbolic pointer identities, and rejects missing or ambiguous targets.
The rebinder uses actual new link addresses with exact inline symbol
layout and zero overlay extents. This permits verification of every
reconstructed byte against its original digest after undoing only the
explicit verified pointer rebases. A new trust format must authenticate
the rebases and canonical digests before any game memory is restored;
existing P0 sealing/packaging gates remain unchanged until the new path
has passed independent parity, corruption and archive checks. No release
approval or device test is implied.

### v2 startup trust and ROM-independent ZIP

The source-only packager binds the portable recipe to the actual new ELF
using all region and overlay identities, exact inline offsets, and actual
new symbol addresses. It seals the same startup trust object with a
version flag, a digest of the exact packaged ELF with its trust record
zeroed, and a digest of a deterministic authentication manifest. The
manifest binds the full recipe, original full-range SHA-256 digests and
explicit old/new relocation words. The first-boot preparer reconstructs
and verifies each original region from the player's verified ROM before
rebasing; the cache appends the authenticated manifest. The C loader
checks the manifest against its immutable ELF digest, checks every new
pointer word and hashes the original representation with only those
words reversed. All bytes are authenticated before any restore writes.
Forged cache digests, altered pointers, trailing data and missing trust
remain fail-closed; the existing v1 path stays intact. v2 retains non-debug
symbol identities for the archive auditor to independently rebind every
pointer from the packaged ELF. The normal ZIP workflow uses no ROM and
will only upload a private review candidate; clean real-ROM reconstruction,
physical validation and public distribution rights review are still gates.

### First-run acceptance is separate from the build

The moved AArch64 fixture and actual host C authentication tests passed
in CI 47472390473, including forged hashes, changed pointer words, changed
manifest and no writes on rejection. The private clean-install acceptance
tool tools/native_romfree_acceptance.py takes an already assembled ZIP and
the owner's verified retail ROM only after package audit/extraction. It runs
the exact packaged prep UI without a display, checks a second boot reuses
cache without the original ROM, verifies every original range/rebase and
rejects forged payload and pointer hashes, truncation, trailing bytes,
manifest corruption and wrong ROM. An interrupted atomic replacement must
preserve the verified cache. Only a sanitized acceptance report is kept.
This does not execute the ARM64 game or assert physical dual-screen/FPS
validation. The ordinary source-only workflow never receives a ROM.

The integrated ROM-free branch now requires all four compile contracts and a strict complete-source census. Any generated-input regression fails CI. The full-link workflow runs on changes to game patches, host code, tooling, contracts or the production Makefile; a successful link is required before any portable ZIP audit. A missing portable reconstruction contract still prevents packaging, never silently ships an unsealed ELF. Earlier branch diagnostic census behavior is retained.

## P1.9: integrate portable recipe into normal source-only CI

The exact prior reference export (private run 47472136293, artifact 15912978576)
contains 1179 ranges, 1006 base reservations, 173 overlay initializers, 175 inline
symbols and 92407 symbolic relocations. Both compressed and raw SHA-256 match the
original exporter log. The structural recipe is now tracked in this private
source branch with provenance. It contains only symbolic identities, offsets,
transforms and hashes, not ROM/ELF/assets. The prior clean-prepare run 47473755168
validated an **older** source revision (a08a74b3) and ZIP de518d33f8681d3fc1f1bec6cb056a78085d863c9b918904eab3327fe0396233.
Do not reuse that acceptance as proof of the newer menu and functional work.
The full-link workflow now requires the real recipe and a completed archive
audit; a green link with skipped sealing is no longer accepted. Exact ZIP
first-boot acceptance and physical verification remain required for the new SHA.
