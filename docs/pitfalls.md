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

## Wrong picture (met)

| Symptom | Cause | Game |
|---|---|---|
| HUD swings with the world although the back buffer and the UI are given | The back-buffer delta mode did not hold the HUD. Give `HudlessColor` + `UIColorAlpha` and no `Backbuffer`: the runtime lays the UI over the warp itself | Death Stranding 2 |
| HUD and world flicker between warped and not | Frame generation presents twice per rendered frame and only one present was warped; show the last warp again on the extra present | Death Stranding 2 |

## Stability

| Symptom | Cause | Game |
|---|---|---|
| Crash on a core swap | The old core left a GPU object or hook alive in `stop` | all |
| Hang on a core swap | A lock held across a call into the core; the loader's gate is shared for callbacks and unique for the swap | all |
| Access violation at an address in no module, right after the feature is created | NGX started on, and the command list made through, the native device. The game's device is ReShade's wrapper wrapped again by Streamline, and NGX binds descriptor heaps made through it. Take the device from the command list of the game's `slEvaluateFeature`, start NGX and make the list through it, and execute the list's inner native list (ReShade's `init_command_list` event) on the native queue | Death Stranding 2 |
| Install fails with "There is not enough space on the disk" | The system drive is full; the loader then finds the old core and refuses it. Free space before starting the game | all |
| Torn core file loaded | A copy taken while the build was still writing; the loader compares size and time before and after the copy | all |
