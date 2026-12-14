# Original RG DS: BananaOS input compatibility (experimental)

Issue: [#1](https://github.com/Luiz-Wendland/oot-rgds/issues/1). The reporter got early gameplay on a modified v1.0.0; this does not validate the new input path.

| | Original RG DS | RG DS Plus |
| --- | --- | --- |
| Stacked drawable | 640 x 960 | 1024 x 1536 |
| Physical sticks | Two | One |
| Shared pad | retrogame_joypad 484b:1101 | retrogame_joypad 484b:1101 |
| F1 | BTN_MODE / SDL Guide | BTN_MODE / SDL Guide |
| F2 | BTN_Z, adc-keys-home | BTN_Z, adc-keys-back |
| Touchscreen | I2C3 upper, I2C5 lower | I2C5 lower |

The firmware supplies the same four ADC axes on both boards. The 0.6.0.1 PortMaster workaround incorrectly removed the real right stick on the original; BananaLinux corrected this in [2c1db681](https://github.com/Bananalinux/BananaLinux/commit/2c1db6816a3748a9da8fb6728ebad90555050818). See the [upstream investigation](https://github.com/Bananalinux/BananaLinux/blob/2c1db6816a3748a9da8fb6728ebad90555050818/docs/investigations/2026-12-rg-ds-right-stick.md) for the evidence and its own hardware-validation limitations. The [original DTS](https://github.com/Bananalinux/BananaLinux/blob/v0.6.0.1/buildroot/board/rgds/dts/rk3568-anbernic-rg-ds.dts) and [Plus DTS](https://github.com/Bananalinux/BananaLinux/blob/v0.6.0.1/buildroot/board/rgds/dts/rk3568-anbernic-rg-ds-plus.dts) specify the same pad and distinct BTN_Z devices.

Board selection follows the upstream helper's precedence: fixed /etc/banana/board, then the device-tree model, then banana.board= on the kernel command line (including universal images). Unknown boards preserve a possible real right stick and log that the board was not recognized; a Plus whose board cannot be identified could still exhibit drift. Only the two known built-in GUID variants receive the port's mapping; external controllers retain their mapping. The process-local SDL user-priority mapping preserves external mappings and prevents a legacy inherited one-stick mapping from overriding the original. No changes to system files or firmware settings.

The [Banana SDL2 patch](https://github.com/Bananalinux/BananaLinux/blob/v0.6.0.1/buildroot/patches/sdl2/0001-banana-panels.patch) maps touches into the lower stacked region. The original also has an upper touch controller, with orientation handled by the kernel. SDL 2.32.10's [Linux evdev backend](https://github.com/libsdl-org/SDL/blob/release-2.32.10/src/core/linux/SDL_evdev.c) uses the open evdev fd as the touch ID. The port resolves the fd and sysfs path, rejects a proven upper I2C3 touch and retains SDL's normal coordinate behavior for an unknown source. Both preparation and gameplay use that rule. There is no additional axis inversion or scaling override. Unknown touch identity is deliberately not a hard failure.

## Minimal device checks (no exhaustive playthrough required)

1. Launch once with an existing US 1.0 ROM; confirm both screens and correct board/drawable in launch.log.
2. Move Link with the left stick and test the original's right-stick camera. On the Plus, left-stick motion must not produce phantom camera input.
3. Tap the four lower-screen corners and a map/item control. On the original, tapping the upper panel must not trigger the lower interface.
4. Check ordinary Start, Home/Back + Start (settings), and F + Start (clean exit); confirm normal save persistence.

Optional: RGDS_INPUT_TRACE=1 logs effective controller mapping, physical input and touchscreen source in the launch log. No physical validation of this revision is claimed; if source detection reports unknown, provide the board, firmware version, and relevant launch.log excerpt.
