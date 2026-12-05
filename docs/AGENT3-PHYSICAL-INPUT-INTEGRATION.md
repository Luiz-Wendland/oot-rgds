# Agent 3: physical input integration

Following Luiz's request to exercise the actual game on this independent
branch, the physical-only sections of banana_platform.c now consume
banana_physical_input.h. No changes to game actions, touch, panel layout,
settings, rendering, frame cadence or telemetry scheduling. No merge of
any other agent branch. The platform hunks are a central-integration
dependency: reconcile the physical input selection/poll/close logic with
any other owner changes before merging. Do not copy the whole platform
file over other agents' work.

On real BananaOS launch, register the official single-stick GUID mapping
after SDL_Init. Only that GUID is preferred and has right axes suppressed;
external controllers and desktop retain their mapping. Log actual mapping
and identity on selection. RGDS_INPUT_TRACE=1 logs the physical N64 mask,
stick/camera and menu state on change, before touch is merged. A/Start
DOWN events from the selected SDL controller are latched until the next
20 Hz pad update. Focus loss and device switch clear pending taps; while
unfocused do not immediately reassert the held SDL state. Desktop scripted
input and probe mode do not consume physical tap events.

The exact mapping comes from BananaLinux v0.6.0 mod_BananaOS.txt. The actual
evdev/SDL behavior from Ports, A/Start response and phantom camera
suppression are still physical gates. The latch does not make game logic
60 Hz or guarantee multiple taps within one update.
