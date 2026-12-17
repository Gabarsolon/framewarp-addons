# How the add-ons work

Each add-on does one thing: just before the game's final picture is presented, it
hands Frame Warp the pre-HUD colour, the depth and two cameras, and shows the
result instead. The game itself is not changed.

## What a game has to give

| Input | How to find it |
|---|---|
| Pre-HUD colour | The last full-size scene colour target before the first UI draw. Found by the probe: a screen-size target with many draws that is then sampled by the final composite. A frame-generation path often copies it out already |
| Depth | The depth buffer with the most draws at screen size. Check its direction and whether it is a copy made before the HUD |
| Rendered camera | View and projection used for this frame, from the game's camera constant buffer or the engine's camera object. Projection jitter, if any, must be removed |
| Newest camera | Rendered camera turned by the input that arrived after rendering started. For a controller: the stick value and the game's turn rate |
| Mask | Anything that must not move: first-person weapon, the character in a third-person view if the camera orbits |
| Output | A screen-size target the final present reads |

## Stages every game goes through

1. **Probe.** The add-on only watches. It lists depth buffers and render targets
   by size, format, binds and draws, and the swapchain's format.
2. **Run Frame Warp with a fake camera.** Feed it a known rotation and see the
   picture move. Proves inputs, states and the output path.
3. **Real cameras, no input.** Rendered = newest. The picture must be unchanged.
4. **Real input.** Extrapolate the newest camera. Judge while turning.
5. **HUD and mask.** Make the HUD stay put and the character not slide.
6. **Frame generation and HDR.** Check both stay correct.

## Developing without restarting the game

- `loader.cpp` builds the add-on ReShade loads. It owns the events and the
  resource table and changes rarely.
- `core.cpp` builds `ds2fw_core.dll`, where the work is. The loader runs a **copy**
  of it from `ds2fw_loaded\`, so the original can be overwritten at any time.
- Within 30 frames of the file changing, the loader calls `stop` on the old core and
  `start` on the new one. The overlay's "Core generation" counts the swaps. A core
  with the wrong API version is refused and logged; that needs a restart.
- Old copies are never unloaded, so no pointer ends up in unmapped code. They are
  freed when the game exits; delete `ds2fw_loaded\` afterwards.
- `stop` releases everything the core made, NGX included. State to keep lives in
  `Host`.
- A crash in new core code still crashes the game.
- `tools\install_dev.ps1 -CoreOnly` copies a built core in safely.
