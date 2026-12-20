# Controls

## Gamepad

| Input | Action |
| --- | --- |
| F2 + Start | Open settings |
| F1 + Start | Exit normally |
| L / R | Change settings tab |
| D-pad | Navigate settings |
| A | Select or edit |
| B | Go back or cancel |
| Start (in settings) | Apply changes |

Gameplay buttons can be remapped under **Controls**.

On the original RG DS, press **Home + Start → Controls → Right stick camera**.
Press **Start** to apply. The normal follow camera defaults to On, with
independent X/Y inversion (both off) and camera sensitivity (50–150%, default
100%). The right stick uses at least 4% deadzone to avoid idle movement.
Test outdoors with Link standing still, outside cutscenes and without targeting.
Compare On and Off in the same spot. The stick never sends C-button actions.

On BananaOS, the RG DS original has two analog sticks (right stick uses the existing camera input path), while the Plus has one. Both share the same SDL controller identity; the detected board selects the mapping. The original's **Home** and the Plus's **Back** are the separate F2 button. Use F1 + Start to exit and Home/Back + Start to open settings. If F2 is unavailable, use the touchscreen Settings button. The original's upper touchscreen is ignored when its I2C source is identified; the lower touchscreen uses the same logical layout on both devices. This support is experimental and awaits hardware testing.

## Touchscreen (bottom screen)

- Live map, status and item shortcuts.
- Settings navigation and editing.

## Image presets

| Preset | Resolution | Presentation target |
| --- | --- | --- |
| Original | 320 × 240 | 20 FPS |
| Recommended | 320 × 240 | 60 FPS |
| My setup | Last applied personal image settings | User-selected target |

Presets change image settings, not audio or controls or gameplay preferences. The original 20 Hz game logic is retained. Targets do not guarantee measured FPS. See [Performance](performance.md).

Use the game's normal save system before exiting. No save states or autosave are included.
