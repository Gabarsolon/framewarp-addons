# Pitfalls, by symptom

What a thing looked like, what it turned out to be, and where. Check this before
spending an evening on a symptom that has been seen. Entries marked *expected* are
risks from reading other people's work, not things we have hit.

## Nothing happens

| Symptom | Cause | Game |
|---|---|---|
| Overlay says "Waiting for ds2fw_core.dll" | The core is not next to `ds2fw.addon64`, or the loader refused it: read `ds2fw-loader.log` | all |
| "Incompatible core, restart the game" | `host.h` changed since the loader was loaded; a loader change always needs a restart | all |
| Add-on missing from ReShade | ReShade without full add-on support, or the add-on is not in the folder ReShade loads add-ons from | all |
| NGX init fails | `nvngx_latewarp.dll` not next to the game, or a driver older than the runtime needs (`ds2fw.log` shows the support bits) | all |

## Wrong picture (expected)

| Symptom | Cause | Game |
|---|---|---|
| HUD or minimap moves with the camera | HUD was in the colour handed over; pass the pre-HUD colour and compose the HUD after, or give the runtime the back buffer | all |
| Weapon or character jitters or slides | Not in the no-warp mask, or orbit camera warped as pure rotation | all |
| Bright outlines or trails around objects | Moving objects warped as static (no motion vectors); worse with frame generation | all |
| Smearing at the screen edges | Fast turns reveal pixels the frame never had; a higher base fps shrinks it | all |
| View overshoots when the stick is released | Newest-camera extrapolation too far ahead; lower the draw-ahead | all |
| Warp does nothing visible | Rendered and newest camera equal, or depth direction wrong | all |

## Stability

| Symptom | Cause | Game |
|---|---|---|
| Crash on a core swap | The old core left a GPU object or hook alive in `stop` | all |
| Hang on a core swap | A lock held across a call into the core; the loader's gate is shared for callbacks and unique for the swap | all |
| Torn core file loaded | A copy taken while the build was still writing; the loader compares size and time before and after the copy | all |
