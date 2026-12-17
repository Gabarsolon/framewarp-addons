# Death Stranding 2: On the Beach (PC)

Status: **probe only.** Nothing is warped. The add-on builds, starts and stops
cleanly in an offline test of its API; it has **not been run in the game**.

## What is known

Known from the user's setup and an earlier VRAM investigation (2026-10-28, game
v1.10.89, exe `Crosshair.exe`):

- Nixxes PC port of the Decima engine, D3D12. The user plays at 1440p HDR with
  DLSS Performance and DLSS frame generation 2x, on a controller, at about 30 fps
  rendered, 60 displayed. RTX 5060 Laptop, 8 GB.
- It already ships Streamline (`sl.interposer.dll`, `sl.dlss_g.dll`, `sl.reflex.dll`,
  `sl.pcl.dll`, `sl.dlss.dll`) and NVIDIA's Reflex. `sl.dlss_nr.dll` and DLSS-NR
  files are present from the user's own setup.
- The user's stack already includes ReShade 6.8 with RenoDX HDR, OptiScaler as
  `dxgi.dll`, and `dlss-enabler`. Load order and who owns the swapchain matter: see
  pitfalls.
- The game logs `DLSSG constants not set. Result: eWarnOutOfVRAM` when VRAM is
  short, so frame generation state is visible in its own log.
- Single-player, no anti-cheat known. Play offline anyway.

## Why it is a good candidate

At 30 base fps one frame is 33 ms old, and frame generation holds a frame back on
top. Stick turns are smooth, so the newest camera is predictable. The game already
has the plumbing a warp needs: DLSS depth and a frame-generation path that exposes
the scene without the HUD (the same two things the Cyberpunk add-on borrows).

## Risks

- Third-person orbit camera: see [frame-warp.md](frame-warp.md#consequences-for-a-port).
- At 30 fps base the warp bridges 33 ms or more: edge smear on fast turns.
- Particles, rain and fast creatures are warped as static (no motion vectors).
- Nothing about the camera is located yet: matrices, look input, HUD boundary.
- Cutscenes and photo mode must pass through unwarped.

## Plan

1. **Probe in game** (this build). Start the game with ReShade, open the overlay,
   stand still, press *Write ds2fw-probe.txt*, then turn the camera and write it
   again. Read which depth buffer and which screen-size targets lead.
2. **Check NGX coexistence**: press *Start NGX and check Frame Warp support* with
   `nvngx_latewarp.dll` in the game folder. Read `ds2fw.log` and the status line.
3. Find the pre-HUD colour and the depth the frame generation path uses (the
   game's own Streamline tags are the strongest hint; OptiScaler logs them too).
4. Find the camera: constant-buffer data that changes every frame with the view.
   D3D12 has no map events, so this is likely done by reading the engine's camera
   object, or by hooking upload copies.
5. Stages 2 to 6 of [how-it-works.md](how-it-works.md#stages-every-game-goes-through).

## Met on the way

Nothing yet.
