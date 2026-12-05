# Native panel hooks on the real donor

The second donor patch exports the original minimap, map marks, equipped-item
icon pointer, HUD values and gameplay serial and enables the original player
item/boot request handlers and pause-tab request. It uses
`PORT_RGDS_NATIVE` only for portable game semantics, not a fake
`__3DS__`. The original 3DS-only stereo commands and capture functions
remain guarded; file select and pause still set the existing menu-input flag.

Apply in the isolated integration worktree after patch 0001:

```sh
git -C /home/luiz/dev/oot-rgds-native-integration apply --check \
  /home/luiz/dev/oot-rgds-native/patches/0002-donor-native-panel-hooks.patch
git -C /home/luiz/dev/oot-rgds-native-integration apply \
  /home/luiz/dev/oot-rgds-native/patches/0002-donor-native-panel-hooks.patch
```

Compile the affected game units with `-DPORT_RGDS_NATIVE` and the real donor
headers. The platform's `rgds_platform_logic_input()` must run once per game
update before input consumption, with game data lifetime valid on the owner
thread. Use the existing `Port_GetHudInfo` and `Port_GetItemIcon` from
ultra_shims.c; don't substitute the test fixture's globals. Preserve the
player's checks for item restrictions and owned boots. The floor map export and selector are now wired to the Linux panel, using
actual donor slots, labels and two 48x85 CI4 halves. Physical touch remains
unverified.

The patch deliberately does not change the map-mark overlay's relocation
branch, the game's DMA/asset byte order, native address model, pause background
capture or rendering targets. Those must be audited as part of the full
game integration, not guessed through a platform macro. Subsequent native-ABI patches wire the production loop and panel. CI
checks patch application, ROM-free compilation, and synthetic panel
input/pixels. No current private ROM run proves the touch actions in gameplay.
