# Full native build bring-up (local, private)

This runbook builds the real private ARM64 ELF from a player-owned ROM,
using the pinned donor and actual SDK headers. The accepted playtest SHA
and later build checks are tracked in [Approved baseline](APPROVED-BASELINE.md)
and [Consolidation](DONOR-CONSOLIDATION.md). Nothing produced by this
procedure is a release artifact.

Run on the development machine that has the verified USA 1.0 dump, donor N64
asset build dependencies and the BananaOS 0.6.0 Bootlin SDK. The helper makes a
new detached worktree, verifies the compressed retail ROM (raw .z64 or ZIP),
uses the pinned donor's documented extraction/source-generation commands and
applies all numbered patches in order. It leaves the reference checkout and
existing port/saves alone. Generated assets and executable stay local.

## SDK provenance (public, pinned)

No SDK ships in the repository, and none is needed to clone or review it. A build needs a cross
compiler and target SDL2, and each part comes from a public source. `tools/ci_banana_sdk.sh` already
fetches, checksums and validates a complete SDK for CI:

| Part | Public source and pin used by `tools/ci_banana_sdk.sh` |
| --- | --- |
| Cross toolchain | Bootlin `aarch64--glibc--stable-2025.08-1.tar.xz`, <https://toolchains.bootlin.com/downloads/releases/toolchains/aarch64/tarballs/>, sha256 `dfb47eee874eef9e8a7fc042eee4e0a183f444b6bcde6a82fef8f009918389c9` |
| Target rootfs and SDL2 runtime | Banana OS release `v0.8.1`, asset `banana-rgds-plus-0.8.1.update.tar` (<https://github.com/JorreFog/BananaLinux/releases>), sha256 `73a969749ce540553363baa963409e3b6470daa26b7cfdc2c3c9b2316607bd7c` |
| SDL2 headers | `SDL2-2.32.10.tar.gz`, <https://www.libsdl.org/release/>, sha256 `5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165`; `configure` generates `SDL_config.h` for the target |
| libdrm headers (opt-in KMS path only) | `libdrm-2.4.131.tar.xz`, <https://dri.freedesktop.org/libdrm/>, sha256 `45ba9983b51c896406a3d654de81d313b953b76e6391e2797073d543c5f617d5` (same version as the `libdrm.so.2.131.0` in the 0.8.1 rootfs) |
| GLES2/KHR headers | `OpenGL-Registry` commit `6af574a1` (sha256 `fa80b86e...`) and `EGL-Registry` commit `aa39a347` (sha256 `30de85ce...`), fetched from codeload.github.com |

    bash tools/ci_banana_sdk.sh /path/to/new-sdk   # pins and checksums are inside the script

The script needs no root. It extracts `rootfs.squashfs` with `unsquashfs` when installed and falls back to
`7z`; both run as the current user. It produces the layout the phase III gates expect
(`sdk/toolchain`, `sdk/rootfs`, `sdk/SDL2/include`, `sdk/libdrm`, `sdk/include`) and the compatibility layout the
port build scripts expect (`sdk/bootlin/bin/aarch64-linux-gcc`, `sdk/sdl-sdk/headers/include`,
`sdk/sdl-sdk/runtime/usr/lib/libSDL2-2.0.so.0`). The gates take it through `P3_ROOT` or `RGDS_PHASE3_SDK`.

Without any SDK, `kms_check.sh` falls back to the host `<include>/libdrm` (see its 2026-12-29 change).

The native linker builds the opt-in KMS module, so it needs the libdrm headers. Pass
`--libdrm-include "$SDK/libdrm"` (or export `PHASE3_LIBDRM_INC`) when the SDK does not sit at
`../sdk/libdrm` next to the build worktree. A fresh clone plus this script needs nothing else.

The pinned donor and ROM are separate inputs; see the sections below.

    python3 tools/build_native.py \
      --donor /home/luiz/dev/oot-3ds-reference \
      --worktree /home/luiz/dev/oot-rgds-native-full \
      --rom '/home/luiz/Downloads/Legend of Zelda, The - Ocarina of Time (USA).zip' \
      --cc "$BANANA_CC" --objcopy "$BANANA_OBJCOPY" \
      --sdl-cflags="$BANANA_SDL_CFLAGS" --sdl-libs="$BANANA_SDL_LIBS" \
      --libdrm-include "$SDK/libdrm"

Set the four variables to the real cross compiler, objcopy, SDL headers and
link flags already used by the local SDK agent. Do not substitute host SDL
or set __3DS__. Use --stage prepare for extraction only, --stage code for the code-only
compile, --stage assets for the private asset plan, or default elf for both
asset passes and the full link attempt. See NATIVE-ASSET-PACK.md.

To continue after successful extraction and patch application without creating
another worktree, from the development repository:

    make -C /home/luiz/dev/oot-rgds-native-full -f "$PWD/Makefile.native" \
      -j8 native-elf CC="$BANANA_CC" OBJCOPY="$BANANA_OBJCOPY" \
      SDL_CFLAGS="$BANANA_SDL_CFLAGS" SDL_LIBS="$BANANA_SDL_LIBS" \
      RGDS_ASSET_PLAN=/home/luiz/dev/oot-rgds-native-full/build/rgds-native-plan

The native Makefile uses the actual donor game/source and asset lists and
separate freestanding/hosted header worlds. It retains overlay static section
renaming and requires defined linker symbols. It excludes 3DS/PICA platform
code and the donor's old fixed-address PC RDRAM mmap shim. A successful link
creates a private experimental ELF under build/rgds-native; it does not
establish title/gameplay or release readiness.

## Host MIPS tools and resuming an interrupted setup

The donor's original Makefile requires GNU MIPS binutils even for its setup
target. The MIPS reference ELF supplies the original asset/VROM layout; the
final game still uses the BananaOS AArch64 SDK.

On Linux, reuse a complete existing MIPS toolchain or build isolated GNU
binutils 2.40 from the official source release (published SHA-256 pinned).
No sudo, package-manager installs, or system PATH changes:

    MIPS_PREFIX="$(bash tools/bootstrap_mips.sh)"

The bootstrap requires a host C/C++ toolchain, GNU make, curl, tar, xz and
sha256sum; it installs only under XDG_CACHE_HOME (or ~/.cache). The donor
still needs its normal host build dependencies and network access for its
pinned compiler/asset tools. The build helper checks all six executables and
assembles/links a big-endian ELF32 MIPS VR4300 object before donor setup.

For the preserved worktree stopped at make setup before any patches:

    python3 tools/build_native.py --resume \
      --donor /home/luiz/dev/oot-3ds-reference \
      --worktree /home/luiz/dev/oot-rgds-native-full \
      --rom /home/luiz/dev/oot-rgds-native-full/baseroms/ntsc-1.0/baserom.z64 \
      --mips-binutils-prefix "$MIPS_PREFIX" \
      --cc "$BANANA_CC" --objcopy "$BANANA_OBJCOPY" \
      --sdl-cflags="$BANANA_SDL_CFLAGS" --sdl-libs="$BANANA_SDL_LIBS"

The resume path checks donor worktree registration, pinned HEAD, clean
tracked files, and the existing ignored retail ROM digest. It never resets
or overwrites the worktree. It is limited to the pre-patch setup/reference
phase; after native patches, continue with the native Makefile instead.
Both donor Make invocations use the same explicit MIPS_BINUTILS_PREFIX.
No target compilation flags are changed.

## Known blockers, not bypassed

- The GBI static relocations, packet sizes and native scene fields now have
  AArch64 regression coverage. The two-pass asset planner uses original spec
  grouping, actual ELF symbol sizes, relocated VROM bounds and rejects stale
  or ambiguous partial DMA. It still needs the real ROM-generated objects;
  changed partial-read offsets require semantic review before boot.
- SystemArena and SysCfb use a 64 MiB low-address arena, reserved without
  MAP_FIXED, separate from libc/SDL allocations and the low static image.
  Audio address operands reject out-of-range pointers. The remaining
  call sites that use stack/host pointers and full audio-bank layouts must
  be checked on the real compiled game; tests are not hardware certification.
- Depth and color-image readbacks (including donor zbuffer hooks), N64
  platform guards, overlay reset semantics, audio task ABI, save serialization
  and actual touch gameplay still require full-game integration/runtime tests.
- No PICA symbols, ignored unresolved links, fake success returns, or fallback
  to the previous port should be used to get a green link.

If a stage fails, keep the first failing source and compiler diagnostic;
the helper preserves the worktree. Do not commit ROMs, generated assets, logs
containing private asset data, executables, or saves. No install/ZIP target
exists; docs/VALIDATION.md is the release gate.

## Audio table ABI (native second pass)

The table C sources cannot initialize u32 fields with symbol addresses on
LP64. Native compilation generates build/rgds-native/generated/rgds_audio_constants.h
from the already linked MIPS reference. All three audio segments are linked
at VMA zero in the donor spec; Start is a segment-relative offset, Size is
an absolute symbol. These are compared with the donor's pinned retail
audio_syms_stub.ld because native DMA reads raw retail audio data, not
the rebuilt MIPS ROM. No pointer truncation or invented values is used.
Alias rows retain the donor macro's original index and zero size.
The three native tables use one writable AudioTable flexible-array object;
header layout follows the native uintptr_t and the entries remain 16 bytes.

To resume an already patched private worktree, reconcile the corrected
0011 ext_ptr hunk (it preserves the 0007 Linux heap-range guard) and the
separate 0013 interface.h native extern guard if locally applied.
Apply 0012 audio changes once; apply 0013 only if not present.
The existing VROM plan need not be regenerated:
only code objects and a separate private audio header change, not the
first-pass asset objects. Run the same native-elf make invocation above.
If the MIPS reference layout disagrees with the pinned retail symbol list,
stop and inspect that difference; never use guessed offsets.

This is not a soundfont ABI or audio playback fix. The donor's raw audio
DMA reads N64 big-endian bytes; the 3DS-only byte swap and 32-bit soundfont
pointer-slot relocation are not a valid LP64 conversion. The audio bank
loader, relocation threshold, low-address allocation, message queues and
physical PCM output require separate validation. Keep the original mixer
and SDL PCM sink.

### Reuse from the previous ARM64 port

The old port's tools/oot-arm64-audio.py fixes scalar queue receive sites;
the pinned 3DS donor still has the same six unsafe receives in thread.c
and load.c. Patch 0014 receives into a real OSMesg or discards an unused
message, then decodes only integer payloads. Pointer-valued messages are
not truncated. The ROM-free test compiles the original audio source and
exercises external-load, reset and script-load messages under AArch64 QEMU.

The old port's font64 decoder/cache is relevant to the next runtime
blocker: it constructs native Sample/Instrument/Drum graphs from checked
big-endian wire offsets and reserves cache space for the native graph.
Do not simply enable the 3DS byte-swap path on LP64. Before adapting that
decoder, compare actual field layouts, envelope endianness, bank address
bounds, sync and async cache allocations/eviction, and preload lifetime.
The old port's DMA saturation/completion checks are also worth reviewing
against this donor; a queue error must not look like successful DMA.
Neither decoder integration nor DMA behavior is claimed fixed by 0014.

### Soundfont decoder module

The bounded `font64` decoder and cache adapter are reused from the
previous ARM64 project (oot-rgds-test, experimental/rgds64-native-fi).
Unlike that version, this donor expects native-endian font envelopes:
the decoder follows reachable envelope commands and converts s16 fields,
rejecting malformed indices and immediate GOTO cycles. The original wire
bytes remain in the front of a cache allocation, the graph and sample
inventory in its reserved tail. No assets or ROM bytes are in this repo.
The regression compiles the graph layout against actual donor headers and
runs synthetic shared-node, endian, cache reuse and rejection cases.

### Native soundfont cache integration (patches 0015-0016)

Both sync and async font paths allocate the expanded cache capacity but DMA
only the original aligned wire length. The raw data stays at the front;
the validated native graph lives inside the same cache entry, so cache
eviction owns all of it. The 2 MiB low static audio heap and 6x font cache
reserve reuse the previous ARM64 bring-up sizing; init/permanent and parent
session splits are checked, and the real LP64 allocation footprint must
still be checked on hardware. The N64 mixer, AI cadence and SDL PCM sink
are not replaced.

The donor's normal sample preloads remain enabled. Distinct marked samples
are collected in relocation order with a bounded scratch list; evicting a
font or overlapping a temporary sample cache cancels the affected pending
preloads (the native PI handler is synchronous per chunk), delivers the
completion once, and clears stale graph pointers before reuse. On reset,
transient graph owners are cleared, permanent ones survive, and no new
async chunks are submitted for canceled jobs. The donor's sequence-backed
envelopes remain BE; only those are swapped by the existing ADSR reader.

CI compiles the real loader/heap/playback/effects units and tests a synthetic
font through the actual native relocation function and cancellation path.
This does not establish complete retail font coverage, cache pressure under
gameplay, or audible PCM on the device. No VROM plan regeneration is needed
for these code/heap changes. Apply patches 0015-0016 once in a private
worktree already reconciled through 0014.

### Native cartridge DMA admission (patch 0017)

The donor's native PI shim is synchronous: each admitted request must
produce one completion before returning. The patch validates cartridge
request/queue bounds, prevents unsigned cache-size underflow, and does not
consume reuse entries or frame DMA descriptors for rejected/saturated
transfers. Valid cache hits still work at the descriptor limit. The
original game can naturally decline a sample fetch when no buffer is
available; no synthetic completion or silence backend is added.

A failed or missing mandatory completion, invalid script/preload result,
or unexpected PI request is a fatal bring-up diagnostic, not fake
success. This deliberate fail-fast behavior exposes the next real issue
instead of leaving a broken asynchronous load pending. It is not a
release recovery policy. CI tests the actual donor load and sample-cache
functions with a ROM-free synchronous handler and compiles the real PI
shim. Physical PCM output and sustained load remain hardware gates.

### Native audio boot and repeated initialization (patch 0018)

The hosted entry point and game loop call Audio_PortInitTables and
Audio_PortEnsureNullChannels, but the pinned donor defined these only
under __3DS__. Enable the actual helpers for PORT_RGDS_NATIVE without
setting __3DS__ globally or adding fake link stubs. CI compiles the actual
game audio/session units and checks the definitions. Native table init
also checks alias targets and u32 range overflow, and an identical second
initialization does not add the ROM base twice. The synthetic runtime
fixture exercises this behavior. The donor's original full Audio_Init
still runs; no boot/runtime success is claimed.

### Generated segment constants versus extern declarations (patch 0019)

The local second pass found a collision in src/code/main.c: the port
header defines _buffersSegmentEnd as a pointer constant, but the
N64 extern array declaration was still enabled for Linux. Guard that
declaration by the absence of the macro (and retain the original 3DS
guard). Native Main already uses the low host arena rather than that
N64 address. No values, asset layout, or runtime behavior are changed.
CI compiles the real Main TU using a separate segment-header directory
and the same preprocess/lower/compile pipeline. The source audit reports
other exact extern/macro name overlaps, including inactive guards; those
are candidates for inspection, not automatic replacements. No VROM plan
regeneration is needed. Apply 0019 to the existing worktree and resume
the previous native-elf invocation.

### Broad remote ROM-free compile census

The separate Native ROM-free compile census workflow uses the real game/port
source list and flags from Makefile.native, applies all donor patches, and
runs preprocess -> native Gfx lowering -> AArch64 object compilation per TU.
It continues after individual errors and reports the complete inventory.
A separate include directory contains the donor's checked-in segment
constants, not a real repacked asset layout. Sources blocked by recognized
generated includes are explicitly reported, not stubbed out. Unknown
missing includes and actual compiler/lowering errors fail the census.

Only a JSON diagnostic report is uploaded (no preprocessed data, objects,
ROM, extracted assets, or linked game). Objects stay in temporary storage.
This complements the targeted QEMU/graphics/audio regression, not a complete
native-elf build: the real private generated assets, plan values, target
SDL/Bootlin ABI, full link and physical device still require local validation.

### Hosted sources and partial link audit

The ROM-free census can also use genuine Ubuntu arm64 SDL development
headers, extracted from a signed apt package into CI temporary storage.
No arm64 SDL runtime or private Bootlin SDK is installed. The same
Makefile exports HOST_FLAGS and all hosted sources. Successful objects
from both worlds are combined using the cross linker in relocatable
mode; duplicate definitions and invalid relocations are real diagnostics.
The undefined-symbol list is explicitly partial: uncompiled generated
sources, target libraries and linker-defined symbols are not present.
Neither a partial object nor its dependencies are published. Only the
text diagnostic report is retained. No full-link or BananaOS ABI claim.

### Native formatted output (patch 0020)

The donor's link-only _Printf stub returned zero for every request. Its
actual sprintf/vsprintf and PrintUtils wrappers call _Printf, so the
native build would silently discard text. Guard the stub out of the
Linux build and supply a hosted libc formatter with the real callback
ABI, retaining the original donor wrappers. The callback receives a
single formatted span; this matches the donor sprintf and GfxPrint
callbacks' full-span semantics but is not a byte-identical implementation
of N64 formatter extensions. The AArch64 test calls the actual wrappers
with integer, width, floating-point, variadic and callback cases.
This is a code-only change; no new ROM extraction or VROM plan is needed.

### ROM-free boundary observed on CI

Run 47162883204 at f06efe7 compiled 313 of 708 translation units and
linked all 313 as a relocatable object without duplicate-definition or
relocation errors. 393 units required recognized generated inputs; two
more (z_kanfont.c and z_message.c) require text/message_data.h, generated
by the donor's make setup through tools/extract_text.py from retail ROM
segments. Treat these exact text header names as generated-input blockers,
not source compilation errors. They are not replaced by placeholder text.
The partial object's unresolved references are not a final-link result.
After this remote boundary, retain the existing private asset/VROM plan
and use the same local native-elf command, optionally with make -k to
collect independent source errors in one run. No asset regeneration is
implied by code-only patches 0019-0020.

### Native CPU depth queries (patch 0021)

The partial link exposed two missing native functions, Port3ds_RequestDepth
and Port3ds_GetDepth, consumed by zbuffer_port.c for point-light glows
and the sun lens-flare test. The GLES backend now retains D24 in a
sampleable depth texture at the actual 320x240 target. On the first CPU
query of a completed canonical frame, it packs D24 through a separate
RGBA8 GLES3 pass and reads that color target (portable GLES3 ReadPixels).
Subsequent queries share the CPU snapshot. Interpolated poses cannot
publish depth; no depth readback is performed on unused frames. The
native reader uses bottom-up 320x240 coordinates, preserving the donor's
N64 z encoding. The 3DS rotated/pillarboxed mapping is unchanged.
The test links the actual donor zbuffer_port.c and exercises asymmetric
geometry, far clear, one readback per frame and no intermediate capture.
The additional depth texture/readback cost and fidelity on Mali/Panfrost
remain hardware validation items. This is a required missing-symbol
implementation, not a renderer replacement or a performance claim.

### Raw cartridge DMA and native request ABI (patch 0022)

The partial link also exposed DmaMgr_DmaRomToRam, which was omitted when
the donor replaced z_std_dma.c. Implement its original raw read contract
over the already verified local decompressed cartridge image, without
routing through native VROM relocation. The regular sync/async requests
still use the audited native map. Use the real dma.h DmaRequest and size_t
signatures in the native branch, reject oversized requests before narrowing
to the bounded internal u32 copy length, and check completion admission.
The actual shim and actual native map are linked in a ROM-free AArch64
test using synthetic bytes. No game files, save data, or executable
are published. The VROM plan is unchanged.

### Retail final-link corrections (sample offsets and debug-only font)

Local native-elf at b537df8 compiled C but reported 712 unresolved
SampleBank_*_SAMPLE_*_Off references. The donor samplebank compiler
emits an absolute bank-relative offset and corresponding section label.
native_audio_offsets.py checks the existing reference ELF against the
retail bank inventory, requires SHN_ABS, bounds within that bank and
label = bank start + offset, then emits a private linker script. The
AArch64 data objects keep their real sample offsets; runtime audio
continues decoding the raw ROM soundfonts. The linker script is
regenerated independently, without changing the VROM plan. CI uses a
synthetic MIPS ELF and actual AArch64 relocations, including offset zero
and a second bank with nonzero start. No sample bytes or offsets from
the private ROM are committed.
z_moji.c is included only under DEBUG_ASSETS in spec/spec. Its two
font symbols do not exist in the retail asset inventory. Match that
retail source selection (the normal message/font/GfxPrint code stays).

### Retail 64DD boundary and cutscene normalization (patch 0023)

The native Main already deliberately does not load a Nintendo 64 disk
drive MIPS overlay. The otherwise linked func_800AD410 wrapper still
attempted this path and called func_801C6E80 (LeoDriveExist in NTSC).
For the supported retail cartridge on RG DS report the absent physical
drive in the existing status fields, preserving the wrapper lifecycle.
No unsupported disk driver or executable MIPS overlay is introduced.

The donor's actual Cutscene_ForgetNormalizedRange implementation and
packed-command endian normalization were gated by __3DS__. Enable them
for PORT_RGDS_NATIVE, including scene-load and script-processing hooks.
Use Linux executable start/end bounds to distinguish linked static data
from arena copies. Restored overlay data must be normalized again;
scene loads must likewise invalidate the per-load set. The CI compiles
the exact normalizer extracted from the patched donor (full z_demo.c
requires generated scene headers), tests packed text fields and cache
invalidation on AArch64 and links the actual retail 64DD wrapper.
Actual scenes and cutscene camera/music behavior still require hardware
testing. No VROM plan regeneration is necessary.
