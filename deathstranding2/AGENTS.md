# Death Stranding 2 development

Read the root AGENTS.md and this folder's README first.

- Target is the Steam/Epic PC build (Nixxes port, Decima engine, D3D12). The user
  plays with DLSS 2x frame generation and a controller, about 30 fps rendered.
  Read `docs/death-stranding-2.md` before touching anything.
- Development is hot-swappable: `src/core.cpp` reloads live, the loader and
  `src/host.h` need the user to exit the game. The user launches and closes it;
  never close a game the user is playing. Install loader changes on their exit.
- The user's stack: ReShade 6.8 with RenoDX HDR, OptiScaler as `dxgi.dll`,
  dlss-enabler. Do not disturb it; the game folder is theirs. Install with
  `tools\install_dev.ps1` only.
- Never touch the game's own Streamline or NGX files. `nvngx_latewarp.dll` is
  added beside them and is never committed.
- Today's core is a probe. The order of work is in `docs/death-stranding-2.md`
  ("Plan"); do not skip stages. A build that compiles proves nothing about the
  picture.
- Do not claim a warp works until `ds2fw.log` and the user's eyes confirm it while
  turning. Do not ship a diagnostic build as a release.
- Delete `ds2fw-probe.txt` and any capture as soon as it has been read.
- Keep a persistent Enable hotkeys checkbox at the bottom of the overlay.
