# Hot reload for ReShade add-ons (D3D12)

Change your add-on's code while the game keeps running. x64.

Unlike the D3D11 helper in the sibling DLSS add-ons repository, this one is not a
separate example: the real add-on is the reference. Copy
[`deathstranding2/src/loader.cpp`](../../deathstranding2/src/loader.cpp) and
[`host.h`](../../deathstranding2/src/host.h) into a new game folder and rename the
`ds2fw` names.

## How it works

- `loader.cpp` builds the add-on ReShade loads. It owns the events and tracks every
  resource's description in `Host`.
- `core.cpp` builds `ds2fw_core.dll`, where the work lives.
- The loader runs a **copy** of the core from `ds2fw_loaded\`, so you can overwrite
  the original at any time. Within 30 frames it calls `stop` on the old copy and
  `start` on the new one.
- Old copies are never unloaded, so no pointer can end up in unmapped code. They are
  freed when the game exits.

## Use

1. `cmd //c '.\build_dev.bat'` once (loader and core), install both with
   `tools\install_dev.ps1`, start the game.
2. Edit `core.cpp`, `cmd //c '.\build_dev.bat core'`, then
   `tools\install_dev.ps1 -CoreOnly`. The overlay's "Core generation" goes up.

## Rules

- Changes to `loader.cpp` or `host.h` need a game restart.
- `stop` must release everything the core created, NGX included, and wait for the
  GPU first once the core records work.
- State a core must keep goes in `Host`. State in the core is lost on every swap.
- Callbacks run on several threads. No lock held across a D3D, ImGui or core call.
- A crash in the new code still crashes the game.
- Releases ship the same two files; the add-on stays swappable for users too.
- Delete the `ds2fw_loaded` folder when you are done.
