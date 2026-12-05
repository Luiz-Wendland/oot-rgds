# Agent 3 integration handoff (base d2a07fe)

## Concrete audio bugs

- In the pinned donor (2e5f586466b95fd64eb82914a1fc5e83e3de3f94), 
  AudioThread_QueueCmd in src/audio/internal/thread.c enables byte-order 
  conversion only under __3DS__. AudioCmd reads the opcode and arguments
  by byte. Native little-endian Linux therefore reverses the four command
  bytes: for example the global INIT_SEQPLAYER command 0x82 with arg2=0
  is read as opcode 0, instead of starting a sequence. Signed 8-bit and
  unsigned 16-bit payloads also use the N64 high-byte/high-half placement.
- The scalar wrappers cast a 4-byte float/integer to void**; the LP64
  queue function reads a full 8-byte pointer. Native scalar storage now
  copies exactly four bytes into the union, clearing the upper bytes,
  while direct pointer callers retain the original pointer-width API.
- The donor's two sequence table pointer reads in seqplayer.c and its
  native note-layer predicate in playback.c were still 3DS-only.
  Apply those exact donor paths in native Linux as well. The original
  note/mixer algorithms, rates, update order and SDL queue policy are
  unchanged.
- Do not duplicate the soundfont/envelope fixes: patch 0016 already
  enables AUDIO_RELOCATED_ADDRESS_START and Audio_AdsrUpdate's sequence
  envelope byte-order handling for native Linux.

The provisional patch is `0093-donor-native-audio-command-endianness.patch`.
It applies after the original base stack; reserve/renumber only during
central integration if needed. Existing patches remain untouched.

## Evidence and testing

- Commit 803bffe: separate inspected/generated nonzero PCM from SDL-accepted
  nonzero PCM, per-channel peaks, unavailable-device and oversize counts.
  No recording or export of game sample data. The log reports windows in
  submitted PCM frames (not wall-clock seconds).
- Commit a892b7a + 5074a9a: enable the fixes above and extend the existing
  actual donor queue regression, including opcode/arguments for sequence
  start, float volume, signed IO/transposition, unsigned filter gain,
  signed tempo payload, full-width pointer and ring wrap.
- Checked exact hunk contexts against the pinned source with the preceding
  patches affecting thread.c and audio.h (0012, 0014, 0016, 0017).
- Executed an isolated x86-64 LP64 C reproduction of the queue routines
  with ASan/UBSan and minimal layout-compatible types: native path passed
  scalar/pointer packing and ring wrap; the original scalar pointer cast
  triggered an 8-byte stack-buffer-overflow read. This was not a full
  donor build, not AArch64 QEMU and not a physical device test.
- The shared P0 workflow invokes tools/test-native-audio.sh donor and
  therefore exercises the extended fixture after integration. Its branch
  trigger does not cover this agent branch. Run the standalone PCM
  regression with `bash tools/test-agent3-audio.sh`.
- Real ROM title music and separate menu/gameplay SFX must be checked.
  The restored dispatch can reach previously unexercised audio loader
  paths. Do not claim audible output from queue or amplitude metrics.

## Input: dependency on the shared platform owner

BananaOS v0.6.0 mod_BananaOS.txt explicitly removes rightx/righty for the
built-in RetroGame joypad GUID 190000004b4800000111000000010000 (issue
JorreFog/BananaLinux#344). Both RG DS and Plus have one physical stick;
ABS_RX/RY are disconnected ADC channels. Firmware run-gw has an explicit
mapping, run-port itself does not; a PortMaster script can source the
corrected mapping while an independent Ports script may not. No on-device
effective SDL mapping has been captured for this build.

Requested platform integration (no edits to banana_platform.c here):
- In rgds_platform_open, after SDL_Init and before controller_scan, install
  or verify the firmware mapping for this exact GUID, without changing
  unrelated controllers. In controller_scan log the selected joystick
  name, GUID and effective SDL_GameControllerMapping (free returned string).
  Prefer the built-in pad on real hardware if multiple devices are present,
  only after checking the effective identity.
- In rgds_platform_logic_input, set gPortCamX/Y to zero for that built-in
  GUID, even if SDL exposes the phantom axes. Do not suppress a real
  external right stick or desktop development input. Preserve all current
  face-button, trigger and D-pad behavior until physical tests.
- Confirm physical A (BTN_EAST / b1 / SDL A / N64 0x8000) and Start
  (BTN_START / b9 / SDL Start / N64 0x1000) via real Ports launch.
  Agent 4 owns optional cutscene/dialogue actions; agent 2 owns touch.
  L2 boots is donor parity candidate, not included.

Firmware evidence:
https://github.com/JorreFog/BananaLinux/blob/v0.6.0/system/rootfs/usr/share/banana/portmaster/mod_BananaOS.txt
https://github.com/JorreFog/BananaLinux/issues/344

## Audio route: physical gate

The firmware's bananad selects AW88166 speakers or RK817 headphones,
Bluetooth or null/hold through /run/banana/asound.conf. Do not force
hw:0 or hw:1. Compare the actual default playback/mixer with a known
audible port on the same 0.6.0 firmware. The old Mario issue records ALSA
success on 0.5.3.6, not confirmed audible output on 0.6.0.

Capture the new [native-audio-signal], [native-audio-phase] and [audio]
lines during title music, then menu clicks, then gameplay SFX. Separately
record the actual route (cat /run/banana/asound.conf; cat
/run/banana/mixer; cat /proc/asound/cards; aplay -l if installed) and
the audible result. Never change or reset the firmware mixer as part of
this diagnostic. Nonzero PCM with no physical sound is a route/device
investigation; zero PCM is still upstream generation.

Agent 5 may consume rgds_audio_signal_stats() from banana_audio_signal.h
on the owning thread; cumulative accepted frames are not ALSA playback.
No ROM, assets, saves, executables, images or PCM captures published.
