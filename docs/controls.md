# Controls and settings

## Open and use settings

Press **F2 + Start** to open Settings. The dedicated F2 button is **Home** on
the original RG DS and **Back** on the RG DS Plus. The chord is kept separate
from remappable game buttons. If the chord is unavailable, use the **Settings**
button on the lower touchscreen.

In the menu, **L/R** changes tabs, the **D-pad** moves and changes values,
**A** selects/edits, **B** goes back or cancels, and **Start** applies pending
changes. The lower touchscreen can also navigate and edit. A successful
settings write leaves the menu open and shows **Settings saved**; press
**Start** again to leave the menu. **Applied, sync failed - Start to retry**
means the new settings are already active and the settings file was published,
but syncing its containing directory to storage did not complete. Keep the menu
open and press **Start** to retry that sync; this message does not mean the
settings were rolled back. A failure before publication is different: the new
settings were not made live, and the previous settings remain in effect. If a
write or sync fails, check available storage and make room before retrying.

On the original RG DS, press **Home + Start → Controls → Right stick camera**.
Press **Start** to apply. The normal follow camera defaults to On, with
independent X/Y inversion (both off) and camera sensitivity (50–150%, default
100%). The right stick uses at least 4% deadzone to avoid idle movement.
Test outdoors with Link standing still, outside cutscenes and without targeting.
Compare On and Off in the same spot. The stick never sends C-button actions.

On BananaOS, the RG DS original has two analog sticks (right stick uses the
existing camera input path), while the Plus has one. Both share the same SDL
controller identity; the detected board selects the mapping. The original's
**Home** and the Plus's **Back** are the separate F2 button. Use F1 + Start to
exit and Home/Back + Start to open settings. If F2 is unavailable, use the
touchscreen Settings button. The original's upper touchscreen is ignored when
its I2C source is identified; the lower touchscreen uses the same logical
layout on both devices. This support is experimental and awaits hardware
testing.

If the game loses focus or is suspended while you are holding buttons, release
all held buttons after returning to the game. This lets input resume from a
known neutral state instead of leaving a held input active.

## Image profiles

The **Presets** tab contains these built-in image profiles:

| Profile | Upper render resolution | Presentation target |
| --- | ---: | ---: |
| Original | 320 × 240 | 20 FPS |
| Performance | 320 × 240 | 60 FPS |
| Balanced (recommended) | 480 × 360 | 60 FPS |
| Quality | 640 × 480 | 30 FPS |
| Custom | Your saved personal image settings | Your selected target |

The RG DS Plus can also select 1024 × 768 in the Image tab. The original RG DS
supports up to 640 × 480. Availability is determined by the detected board;
unavailable sizes are not selectable. These are upper-render sizes, not panel
sizes. The lower panel keeps its own logical layout. Higher render sizes can
reduce performance, and a target is not a guarantee of physical panel FPS.
Game logic remains at 20 Hz.

To personalize the image, open **Settings → Image** and change resolution,
frame-rate target (20/30/60), filter (None, Scanlines, or Light CRT), filter
intensity, or RDP dithering. Apply with **Start**. Changing an image field
creates/updates **Custom**; the last applied custom image is remembered when
you select another built-in profile and return to Custom. If no custom profile
has been saved yet, selecting Custom opens the Image tab so you can create it.
Other preferences—audio, controls, and gameplay options—are independent of
these image profiles.

## Gamepad differences

Both models use the detected controller mapping. The original RG DS has two
analog sticks; the RG DS Plus has one. On the original, the **Right stick
camera** option is under **Settings → Controls** and is enabled by default
when available. Its camera inversion and sensitivity options are separate
from the left-stick/game deadzone settings. The Plus has no right stick, so
that camera input is not available there.

Gameplay buttons can be remapped from the **Controls** tab's **Button
mapping** subpage. F1/F2 system chords remain reserved and cannot be disabled
by remapping. The
original RG DS upper touchscreen is ignored when BananaOS identifies it as a
separate upper-screen touch source; lower-screen touch controls are shared.

## Exit and save behavior

Press **F1 + Start** to request exit. This opens an **EXIT GAME?** confirmation
on the lower screen with **Cancel** selected by default. Use **left** to select
**Yes** and **right** to select **Cancel**; **A** confirms the selected button
and **B** cancels the prompt. Touch selection takes effect only when the touch
begins and ends on the same button. Unsaved progress may be lost if you confirm
without saving in-game.

Use the game's normal save system. The standard package does not expose
save-state slots. It may also contain an optional safe-point autosave feature
in other/private builds, but that feature is disabled in the normal package;
do not assume it is available unless its setting is actually shown.
When that optional autosave is enabled, the in-game **SAVED** notice is shown
only after the save file and its containing directory have been synchronized
successfully. That notice is distinct from copying the SRAM image to the
launcher-managed backup directory.

See [Installation](installation.md) for save paths and backup behavior, and
[Performance](performance.md) for measured performance limits.
