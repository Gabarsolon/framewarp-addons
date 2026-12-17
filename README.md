# Frame Warp add-ons

NVIDIA Reflex 2 Frame Warp for games that never had it, as ReShade add-ons. Frame
Warp re-aims the finished picture with the newest mouse or stick input just
before it is shown, so the camera follows your hand at the display rate even when
the game renders at 30 fps or sits behind frame generation.

| Game | Folder | GitHub | Nexus Mods |
|---|---|---|---|
| Death Stranding 2: On the Beach (PC) | [deathstranding2](deathstranding2) | In development: probe only, nothing is warped yet | — |

Each folder has its own requirements, install steps and known issues. All need an
NVIDIA RTX card, ReShade with full add-on support and `nvngx_latewarp.dll`, the
Frame Warp runtime that ships with THE FINALS (not included, see
[docs/frame-warp.md](docs/frame-warp.md#getting-the-runtime)).

What Frame Warp is, what it is not, and how a game has to feed it is in
[docs](docs). Everything about a game that was learnt, by symptom, is in
[docs/pitfalls.md](docs/pitfalls.md).

**Update the add-on without restarting the game.** The add-on is two files: a
small loader and `ds2fw_core.dll`, which holds all the work. Overwrite the core
while the game runs and it is swapped in within half a second. See
[tools/hot-reload](tools/hot-reload).

**Single-player only.** Do not load these into a game with anti-cheat or online
play. Frame Warp is not an officially supported feature for these games.

Not affiliated with any game publisher or with NVIDIA. The Frame Warp wrapper is
adapted from [chasmlol/reflex2-warp-lab](https://github.com/chasmlol/reflex2-warp-lab)
(MIT); the same author's
[reflex2-framewarp-reshade](https://github.com/chasmlol/reflex2-framewarp-reshade)
is the Cyberpunk 2077 add-on this project follows.
