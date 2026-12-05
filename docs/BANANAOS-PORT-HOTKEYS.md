# BananaOS controls and port hotkeys

Current reference: [`da9d639`](APPROVED-BASELINE.md) on RG DS Plus.
Physical event capture established the following device mapping:

| Button | Linux event | Source |
| --- | --- | --- |
| F1 | `BTN_MODE` (316) | `retrogame_joypad`; SDL Guide on the built-in mapping |
| F2 | `BTN_Z` (309) | `adc-keys-back`; distinct evdev node |
| Start | `BTN_START` (315) | `retrogame_joypad` |

- **F1 + Start:** normal exit with SRAM flush. This does not save your
  location or create a save state; use the game's ordinary save flow.
- **F2 + Start:** opens the lower touch menu, pausing game and audio.
  The desktop mode, or a device without readable F2 input, exposes a
  **Settings** touch fallback. A handled Start must not reach the game.
- F1 alone, F1 + volume, and F1/F2 + X/Y have no port actions. Volume
  and backlight shortcuts remain BananaOS's job. Start alone still
  pauses the game normally.
- **Advanced > Performance overlay:** Off, Simple (host presentation/s and
  logic Hz), or Detailed (available hardware/host metrics). The overlay
  does not enable Panfrost profiling. Diagnostic renderer modes are not menu choices.
- L/R tabs, D-pad navigation, A edits/confirms, B goes back or cancels, and
  Start applies staged settings. Presets (Original, Recommended, My setup) change only four image settings.
  My setup recalls the last applied personal image. Restore controls has its
  own confirmation; B from a submenu returns to the parent.

Implementation: `port/banana_platform.c`, `port/banana_hotkeys.h` and
`port/banana_physical_input.h`. F2 discovery matches name and capability
without claiming the device. Host fixtures cover chord release and touch
ownership; the physical session log records menu open/apply and clean exit
but is not a full input trace for every combination.
