# Reflex 2 Frame Warp

Everything here is **second-hand** unless marked: NVIDIA's launch post, press
coverage of 2026-12-10/12, and the READMEs and notes of chasmlol's
[reflex2-warp-lab](https://github.com/chasmlol/reflex2-warp-lab) and
[reflex2-framewarp-reshade](https://github.com/chasmlol/reflex2-framewarp-reshade)
(MIT). We have not yet run the runtime ourselves.

## What it does

While the GPU renders a frame, the CPU already has newer camera input. Just before
the frame is shown, Frame Warp reprojects the finished picture to that newer
camera. It does not create or interpolate frames. It fixes **camera rotation
latency** only: click-to-shot, movement and animation still run on the game's
schedule. It was official in one game (THE FINALS) on 2026-12-10; NVIDIA has given
no date for a developer SDK.

## Inputs per call

Per chasmlol's `docs/FINDINGS.md` (v310.7.0 of `nvngx_latewarp.dll`, driven
directly through NGX on D3D12, feature id 15 `NVSDK_NGX_Feature_Reserved15`):

| Input | Notes |
|---|---|
| Pre-HUD colour (`Latewarp.HudlessColor`) | Required. Input state `NON_PIXEL_SHADER_RESOURCE` |
| Depth (`Depth`) | Required. Raw device depth, red channel. `Latewarp.DepthInverted` defaults to 1 (reversed-Z) |
| Output | Required. `UNORDERED_ACCESS` |
| Cameras | Rendered world-to-view and view-to-clip, and the newest ones. Row-major, row-vector (`clip = world * view * proj`). Either four CPU pointers latched during `evaluate`, or a 128-byte GPU `Latewarp.MatrixBuffer` the kernels read when the GPU runs, which can be rewritten after recording (what Streamline's plugin does) |
| Backbuffer / UI colour+alpha | Optional. With a back buffer the runtime blends the warped scene delta into it, so the HUD stays where it is |
| No-warp mask | Optional. Non-zero pixels stay put: weapon, HUD |
| Motion vectors | Accepted, **not read** by any kernel in this build |

`IsRenderedFrame = 1` makes no warp, only an unwarped composite. NGX replaces the
descriptor heaps on the command list: re-bind yours afterwards.

## What it is not (suspected, from chasmlol's kernel reading)

- Not a neural network: under 1 MB, four small compute kernels, one 32x32 blue
  noise table for dither.
- Does not in-paint: revealed pixels keep the un-warped pixel at the same screen
  position, dithered at hole borders. This contradicts NVIDIA's "in-painted from
  prior frames" wording; chasmlol never ran THE FINALS, so the game may drive a
  mode the demo does not. Open.
- Keeps no history: every call warps only what that call was given.
- Ignores motion vectors: moving things are warped as if static.
- Cost about 0.03 ms at 720p on an RTX 5090.

## Consequences for a port

- Screen edges smear in fast turns, worse at a low base frame rate (a 30 fps frame
  is 33 ms stale). Tuning only softens it: draw-ahead, input delay, edge blur.
- Frame generation: NVIDIA says the two are incompatible. The Cyberpunk add-on
  runs both and calls it experimental: it warps generated frames too.
- Third-person orbit cameras rotate about the character, not about the camera. A
  rotation-only warp slides the character. Position change must be part of the
  target camera (the Cyberpunk add-on's `Movement` option). Suspected, untested.
- Only the camera is predicted. The newest camera is **extrapolated** from input
  (the Cyberpunk add-on's "draw ahead"); how good that is decides how it feels.

## Getting the runtime

`nvngx_latewarp.dll` is NVIDIA's and is not redistributed here. chasmlol's route:
download only the NVIDIA files from THE FINALS (free, Steam app `2073850`, no
install) with
[DepotDownloader](https://github.com/SteamRE/DepotDownloader), whose filelist is
in `tools/reflex2-files.txt`. `tools\get-latewarp.cmd "<game folder>"` does all of it, QR sign-in
included, and copies the DLL into the game folder (the Steam sign-in is yours to approve). The sample app id `231313132` is
accepted by NGX for local development. Put `nvngx_latewarp.dll` next to the game.

## Open questions

1. Does a second `NVSDK_NGX_D3D12_Init` on a device the game already uses for
   DLSS and frame generation coexist? The probe's "Start NGX" button is the test.
2. Does the runtime need a driver newer than the user's? (`GetFeatureRequirements`
   reports it; warp-lab used driver 616.56.)
3. Can the matrix route 2 (GPU buffer) be fed late, from a CPU-sampled stick
   value, without stalling?
