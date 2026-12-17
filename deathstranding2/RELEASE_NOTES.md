DS2 Frame Warp 0.1.0 is a pre-release and a probe: it warps nothing yet.

- A loader and a hot-swappable core: `ds2fw_core.dll` can be replaced while the game runs.
- A probe that lists the depth buffers and render targets the game uses.
- A button that starts NVIDIA's Frame Warp runtime on the game's device and reports whether it is supported.

**Installation:** extract beside the game exe, add `nvngx_latewarp.dll` from THE FINALS (not bundled), see `INSTALL.txt`. Requires ReShade with full add-on support. Play offline.

**Testing and limits:** built and checked offline only (the core's API and start/stop). It has not been run in Death Stranding 2.
