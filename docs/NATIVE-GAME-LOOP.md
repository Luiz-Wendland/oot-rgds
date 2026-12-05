# Native donor game loop

Patch 0007 routes Graph_ThreadEntry's actual Graph_Update through
PortRgds_RunUpdate, one update per 50 ms at the selected 20 Hz target. The
original synchronous scheduler calls PortGfx_RunTask with the real OSTask.
It records one display list; frame_clock schedules actual GLES poses and
swaps separately. The game-owned AudioMgr_HandleRetrace runs on 60 Hz
deadlines, using the donor C audio microcode and SDL PCM. The native path
does not copy a 64-byte 3DS OSTask, or call the libctru timing/memory APIs.
The native path uses no asynchronous graphics worker.

The entry point follows the donor's boot sequence (DMA, locale, Main,
audio setup, Graph_ThreadEntry). The data directory must be named
oot-rgds-native, and native SRAM files are distinct from the previous
port. Game-state teardown clears borrowed HUD/minimap pointers.

The real game ran on the [accepted build](APPROVED-BASELINE.md). The
low-address checks deliberately stop rather than passing high pointers to
32-bit commands, and SRAM uses the donor's deferred flush and backups.
Retain these rules across refactors. `frame_clock.c` schedules 20/30/60
presentation targets; settings pause the game and mixer before rebasing
the clock. Host draw intervals do not measure physical panel flips or GPU
execution latency.

## Host swap completion deadline (hardware-driven correction)

The physical f4ad3e22 log reports 59.320 host swaps/s, 19.773 logic Hz,
0.437 ms mean swap submission cost, and 100/100 overrun updates totaling
56.690 ms. The scheduler previously waited until each desired completion
instant before starting SDL_GL_SwapWindow, so even inexpensive blocking
calls systematically lengthened the 50 ms update. A bounded (4 ms max)
filtered estimate of the measured host swap duration now advances only the
submission deadline. The next update still starts no earlier than the
50 ms boundary, no catch-up bursts or repeated images; late/slow updates
still rebase and may drop intermediates. The fixture uses the measured
order of magnitude (0.4 ms) and a larger 4 ms deterministic case. This is
not a claim of physical 60 Hz flips, nor a GPU performance measurement.
Compare native-swap-phase, native-phase, native-frame and native-panel-phase
in actual Kokiri gameplay with both screens enabled, before deciding on
more aggressive tuning. Do not use desktop captures to benchmark pacing.
