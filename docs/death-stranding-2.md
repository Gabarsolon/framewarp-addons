# Death Stranding 2: On the Beach (PC)

Status: **probe only, run in the game.** Nothing is warped yet. The loader, hot swap,
NGX start next to the game's own NGX, feature creation and the Streamline hooks all
work in the running game (2026-12-17, user's PC).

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

## Measured in the game (2026-12-17)

Render 1280x720 (DLSS Performance), output 2560x1440, swapchain `rgb10a2`, DLSS frame
generation 2x (two presents per rendered frame). The game's own Streamline calls,
hooked in `sl.interposer.dll` (2.13.0), hand over every input Frame Warp needs:

| Streamline tag | Resource | Size, format |
|---|---|---|
| depth | `0000018c44c2a130` | 1280x720, reversed-Z (`depthInverted 1`) |
| motion vectors | `0000018ca124a450` | 1280x720 `rg16f` |
| **HUD-less colour** | `0000018ca177bcc0` | 2560x1440 `rgb10a2` |
| scaling input colour | `0000018ca1765b50` | 1280x720 `r11g11b10f` |
| scaling output colour (DLSS result) | `0000018c4458a440` | 2560x1440 `r11g11b10f` |
| UI colour + alpha | `0000018ca177a190` | 2560x1440 `rgba8_srgb` |

Handles are one session's pointers; they change every launch, so read them from the
hook, never hard-code them. The camera constants of the same call: near 0.2, far
10000, vertical fov 0.798 rad, aspect 16:9, world is Z-up, right-handed, looking down
-Z in view space; `cameraViewToClip` is row-major for row vectors with `m22 = 2e-5`,
`m23 = -1`, `m32 = 0.2` (reversed-Z). Two tag calls and one constants call per frame.

Not yet known: whether the runtime accepts a depth buffer at render size (1280x720)
next to colour at output size, or needs the 2560x1440 `r32` depth that also exists;
where frame generation sits relative to ReShade's present; how to turn a stick
value into a camera delta.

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

1. **Probe in game** (done, see above). Start the game with ReShade, open the overlay,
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
   **Stage 2 done (2026-12-17):** the fake camera swings the world while the HUD
   stays still and nothing flickers, checked by the user in the game with 2x frame
   generation. Inputs: the game's HUD-less colour, depth and UI colour+alpha tags
   used at ReShade's present, the camera from `slSetConstants`, no back buffer.

## Met on the way

- The game creates **two** D3D12 devices at start; the first is thrown away at once.
  ReShade loads and unloads the add-on for it, so `core started` appears twice in the
  log. Not a bug.
- With 2x frame generation the game presents twice per rendered frame. Counters that
  reset on every present see an empty interval half the time; roll a snapshot over
  only after an interval that drew something.
- NGX looks for feature DLLs when it first starts. `nvngx_latewarp.dll` copied into
  the folder while the game runs gives `0xBAD00012` (NotImplemented) from
  `GetFeatureRequirements`; restart the game after adding it.
- The render targets are an aliased pool: every texture reports render target and
  unordered access, so usage flags cannot find the DLSS output. The Streamline tags can.
- At ReShade's present the game's tagged HUD-less colour, depth and UI are still
  intact on the present that follows a new `slSetConstants` call, so they can be read
  there without a copy. The other present of each 2x frame-generation pair is shown
  the last warp again.
