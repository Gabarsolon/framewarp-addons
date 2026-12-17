# Death Stranding 2: On the Beach (PC), Frame Warp

**Version 0.1.0, probe only.** The add-on loads, watches the frame, records the game's
own Streamline calls (the depth, HUD-less colour and camera Frame Warp needs) and
can start NVIDIA's Frame Warp runtime. **Nothing is warped yet.** Run in the game on
one PC; see [docs/death-stranding-2.md](../docs/death-stranding-2.md). See [INSTALL.txt](INSTALL.txt) for setup and [CHANGELOG.md](CHANGELOG.md).

Goal: re-aim the finished picture with the newest stick input just before it is
shown, so turning the camera feels like the display rate (60) instead of the render
rate (30) when playing with DLSS frame generation 2x. Why that suits this game and
what could go wrong: [docs/death-stranding-2.md](../docs/death-stranding-2.md).

## Setup

ReShade with full add-on support, `ds2fw.addon64` and `ds2fw_core.dll` next to the
game exe, and `nvngx_latewarp.dll` from THE FINALS next to them (not included; see
[docs/frame-warp.md](../docs/frame-warp.md#getting-the-runtime)). Play offline.

## In the ReShade overlay (Home, Add-ons, DS2 Frame Warp)

| Control | What it does |
|---|---|
| **Core generation** | How many times the core was swapped in since the game started |
| **Probe the frame** | Counts, per frame, the depth buffers and render targets the game binds and the draws that use them |
| Depth buffers, Render targets | The eight busiest of each last frame: handle, size, format, draws, `[screen]` when screen-size |
| **Streamline** | The game's DLSS tags (depth, motion vectors, HUD-less colour, DLSS output, UI) and camera, as the game hands them to DLSS every frame |
| **Write ds2fw-probe.txt** | Writes the full lists next to the game |
| **Start NGX and check Frame Warp support** | Initialises NGX on the game's device and asks the runtime whether this GPU and driver support Frame Warp. Result in the status line and `ds2fw.log` |
| **Enable hotkeys** | Reserved: no hotkey is bound yet |

## Updating while the game runs

`build_dev.bat core`, then `tools\install_dev.ps1 -CoreOnly`. The running game swaps
the new core in within about a second; see
[tools/hot-reload](../tools/hot-reload/README.md). A change to the loader or
`src/host.h` needs a restart.

## How it is built

| Part | Role |
|---|---|
| `src/loader.cpp` | The add-on ReShade loads: events, resource table, core swap |
| `src/host.h` | The loader/core boundary |
| `src/core.cpp` | The probe, the overlay, Frame Warp start and stop |
| `src/slhook.*` | MinHook detours on `sl.interposer.dll`'s `slSetTagForFrame`, `slSetTag` and `slSetConstants`; they record and call through |
| `src/latewarp.*` | NGX wrapper for the runtime, adapted from chasmlol's reflex2-warp-lab (MIT) |

Build needs `SDK` pointing at a folder with `reshade\include`, `imgui` (1.92.5) and
`ngx` with `libs\nvsdk_ngx_d.lib`: ReShade's `include`, Dear ImGui, and the NGX
headers and import library from [NVIDIA/DLSS](https://github.com/NVIDIA/DLSS), and
`minhook` (sources). The Streamline headers go in `deps/streamline/include`: the
`include` folder of [NVIDIA-RTX/Streamline](https://github.com/NVIDIA-RTX/Streamline) tag `v2.12.0`.

## Known limits

- Probe only. No warp, no camera, no HUD handling.
- D3D12 only. Not tested with OptiScaler's `dxgi.dll` swapchain wrapper or with
  frame generation active.
- A second NGX instance next to the game's own is untested and may conflict.
