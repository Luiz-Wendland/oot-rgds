# Private full-game desktop validation

The current reference and scope are in [Approved baseline](APPROVED-BASELINE.md).
Use this runbook to check changes against a private ROM in an isolated guest.

Historical failure, superseded by the accepted physical build:
hardware `f4ad3e22` was not playable: 96 input logo triangles, 47 submitted,
zero changed RGB pixels, then SIGSEGV after Actor_InitPlayerHorse. The
previous VROM frame-loading blocker no longer occurs. The VM boot attempt
stopped before graphics because it was BananaOS 0.5.0; the default executable
requires BananaOS 0.6.0 RG DS Plus.

The real private ELF exposes the existing development SDL/GLES window mode.
It retains the default physical BananaOS admission check, uses the same
AArch64 game, relocated assets, mixer, scheduler, interpreter and replay,
and is not a ROM-free fixture or a simulation of the physical panels.

From a compatible AArch64 Linux guest/userspace with matching dynamic
loader, SDL2, EGL/GLES3 and libc, use a fresh isolated directory named
oot-rgds-native. Incrementally relink the private ELF and run, for example:

    chmod u+x ./oot-rgds-native.elf
    SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy \
    EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 \
      ./oot-rgds-native.elf --desktop --capture-tick 85 \
        --rom /absolute/private/baserom-decompressed.z64 \
        --data-dir /absolute/new/oot-rgds-native

If the older BananaOS custom SDL does not support desktop surfaceless EGL,
use a compatible AArch64 Linux guest/userspace and SDK/runtime instead of
faking /etc/banana/version. The mode does not force a video/audio driver.
A windowed GLES3 session with a controller is also supported.

Optional capture writes one canonical top framebuffer as a local PPM, refuses
overwrite, and never uploads it. Tick is the 1-based logic-update count.
Keep screenshots, ROM, ELF, saves and logs containing assets private. Use
a fresh isolated directory per run. For a crash, stop under GDB at the
first SIGSEGV (or qemu-user -g with gdb-multiarch), inspect backtrace,
registers and shared-library mappings. A user-generated SIGSEGV (si_code -6)
does not report a trustworthy fault address.

First acceptance gate: visible 3D logo and title scene; next save selection
and Kokiri gameplay. Run the actual boot before requesting another physical
test. Desktop success cannot certify Mali timing, panel flips, touch or
physical audio. No target performance claims.

## Deterministic real game input

Set RGDS_DESKTOP_INPUT to the absolute path of a private plain-text script.
Only --desktop reads it. One line per nonoverlapping interval, sorted by
1-based logic tick:

    # first_tick duration button_mask stick_x stick_y [touch_x touch_y]
    550 1 0x1000 0 0
    570 1 0x8000 0 0
    580 5 0 -80 0

These are examples of the format, NOT a verified file-select sequence.
Use actual menu screenshots to choose ticks and buttons. START is 0x1000,
A 0x8000, B 0x4000; stick range -80..80 (positive Y is up). Neutral gaps
release buttons. Optional bottom logical coordinates are a tap on the
first tick only, processed by the same panel handler as normal touch.
The real controller shim consumes the pad state; no save edits, forced
gamestates or bypass of the opening cutscene. Each interval is logged.
For example, a test of touch can use a neutral mask and the coordinate of
the actual lower-panel tab, once gameplay is active. Hardware coordinates
and actual touch still need physical validation.

### Multiple visual gates in one run

Repeat `--capture-tick N` in strictly increasing order, e.g. `--capture-tick 85 --capture-tick 330 --capture-tick 550`. Each capture writes both the canonical 320x240 game framebuffer (`desktop-top-N.ppm`) and the actual composed pre-swap framebuffer (`desktop-stack-N.ppm`) with both panels. Keep these private. The real game input script and capture ticks can be combined to inspect save creation, the opening cutscene, Kokiri, pause/equipment/map, and touch responses without relinking or reproducing the boot separately for each frame. `[native-panel-phase]` reports actual panel CPU/update and upload submission costs, number of HUD rasterizations and successful texture uploads; neither desktop timings nor swap requests certify physical scanout.

### Full-game result at `b5545e2`

On Debian 13 ARM64 under QEMU with SDL2 and GLES3/llvmpipe, the original
file-select menu created character `A` in File 1. After restarting the same
ELF with the same private data directory, File 1 reopened through the normal
confirmation screen. The original introduction rendered the Deku Tree's
narration at tick 1050 and the interior of Link's house at tick 1350. The
lower panel was black in the latter capture. The test was stopped at tick
1685 without a logged crash. Player movement, outdoor Kokiri, in-game touch,
and physical presentation and audio were not validated by this run.

### Software-rendered boot at `33e9a75`

In a fresh test directory on Debian 13 ARM64/QEMU, `prepare_rom.py`
normalized the USA 1.0 retail ROM inside the guest. The private ARM64 ELF
passed the final link audit (1,004 VROM groups, 51,114 linked symbols) and
rendered the Nintendo 64 logo at tick 85 using SDL offscreen and
llvmpipe. The test stopped it at tick 119 with exit status 0 and no
logged game or platform failure. It did not reach the title capture
scheduled for tick 330. This verifies boot with the private linked ELF;
it does not verify player-side ARM64 asset generation or a clean ZIP install.

### Shared ARM64 layout

The private ELF with the new link layout booted under llvmpipe at
320×240 and a 20 Hz presentation target. The tick 330 capture showed
the title sequence (Link and Epona in Hyrule Field); the run reached tick
716 and exited 0 on the test's interrupt. This run did not create or
reopen a save. The layout and VROM audits also passed against the paired
alternate ELF, which was not used for this boot.

At `c276449`, the title with **Press Start** rendered at tick 610.
A separate test started with an empty data directory, created file `A`
through File Select, exited 0, then reopened the same slot after restart.
It rendered the Deku Tree narration at tick 1050 and reached the
interior of Link's house at tick 1350. This used the private ELF and
does not establish outdoor Kokiri gameplay or a ZIP-only installation.
