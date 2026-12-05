# Release menu contract

One integrated player-facing consolidation of the RG DS Plus OoT port.
The renderer, 20 Hz game logic, two physical screens, normal SRAM saves,
reconstruction contract and F1/F2 shortcuts remain unchanged. This is not
a new performance optimization or a claim of physical release approval.

## First layer / second layer

Presets, Image, Controls, Audio, Game, Advanced, in that order.
The existing green/gold opaque touch UI keeps L/R tab navigation, D-pad
selection, A edit, B back/cancel and Start apply. Touch commits on release;
swipes scroll; no All/Saves tabs or X/Y global reset shortcuts. Image
offers resolution, presentation target (20/30/60), dithering and post
filter. Filter intensity is visible only when a filter is selected.
Map zoom remains on the lower map itself and its existing persisted key.
Audio offers master/music/effects; Game has upper HUD, optional enemy HP,
dialogue speed/reveal, supported cutscene skip, reticles and accessibility.
Advanced contains the overlay, specific enhancements and three grouped
fix pages (gameplay, visual, camera). Existing optional flags retain their
keys and saved values. No unverified fixes are silently enabled.
Enemy HP is off for new profiles only. The existing normal save flow is
not changed; no autosave, savestate or diagnostic renderer item is added.

## Image-only presets

| Profile | Resolution | Target | Screen filter | Dithering |
| --- | --- | --- | --- | --- |
| Original (original presentation) | 320x240 | 20 | None | On |
| Recommended | 320x240 | 60 | None | On |
| My setup | remembered | remembered | remembered | remembered |

N64 texture sampling, native dual screens, technical corrections and game
logic are unaffected by the choice. No target rate guarantees physical
scanout. All non-image preferences (including filter intensity, controls,
audio, HUD, overlay, accessibility and game enhancements) survive profile
selection. Manual editing of one of the four image fields stages My setup (internal Custom).
Applying a built-in profile preserves the last successfully applied personal image. Selecting a factory profile after an
unapplied preview does not replace that personal image. With no personal
image, My setup opens Image instead of creating a redundant preset. B cancels
all staged changes when on a root page; B from a subpage returns to its
parent without changing live preferences.

The existing options.txt (config/options.txt when present) is the single
atomic persistence unit. Existing numeric option keys and values remain
readable. New keys preset, custom_resolution, custom_fps,
custom_filter_mode, custom_dithering remember the active profile and the
four image fields. Missing/invalid remembered data is recovered from the
loaded image. Existing saved high resolutions and nonzero deadzones are
retained. A legacy overlay=1 becomes Detailed; overlay_mode=0/1/2 is the
explicit new choice, with a compatibility overlay boolean still written.
No .cfg import/export or JSON parser is introduced in this release.
The shared UI names, header, value pills, footer and confirmation behavior
follow the Mario menu at cbb4053; Zelda has its extra Game tab, its own
20 Hz logic, sensitivity, aim and post-filter controls. Existing numeric
keys and original hardware mappings are deliberately not exchanged.

## Controls / overlay

Button mapping has its own subpage and an action chooser. A conflict with
one other remappable physical button prompts a swap; NONE can be shared.
Ambiguous pre-existing multiple assignments are not silently stolen.
The fixed D-pad and Start and the F1+Start/F2+Start chords stay usable.
Restore controls asks for confirmation and stages only mapping, deadzone, sensitivity and inversion.
The additional deadzone remains 0 for new profiles. Rumble is not exposed
without a verified device/driver and donor bridge.

Off performs no overlay sampling. Simple shows host presentations per
second and logic Hz; it does not read hardware counters or sort timings.
Detailed retains available CPU/GPU/memory/temperature/interval/audio
statistics, marks unavailable metrics N/A and labels interpolated draws
as a diagnostic rate, not separate FPS. Panfrost per-client estimates are
not global GPU busy, frequency is not utilization, host swaps are not
measured panel flips. No profiling is enabled implicitly.

## First launch

The existing dual-screen reconstruction UI is English, with an independent
cover above and real progress below when the lower backlight is known on.
Otherwise the upper panel shows progress. Error/retry messages remain
available on both panels; valid cache opens directly. No fabricated aggregate
percentage, redundant counter, new asset or mandatory cache reset.

## Validation

The host gate exercises exact renderer and donor regressions, real settings
painter and SDL consumers, all curated pages, touch swipes, image-only
profile round trips and restart persistence, failed-write rollback,
legacy overlay migration, conflict/cancel/swap, and simple overlay sampling.
The public ARM64 source-only candidate workflow performs the package audit.
A short physical acceptance of the exact ZIP remains necessary: cold/warm
startup, preset round trip, input, touch, overlay, explicit save/reload and
lid resume. Do not claim final device or redistribution approval from CI.
