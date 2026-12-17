# Frame Warp add-ons

ReShade add-ons (D3D12, x64, C++20) that run NVIDIA Reflex 2 Frame Warp in games
that do not ship it.

| Game | Folder | Source |
|---|---|---|
| Death Stranding 2 | `deathstranding2/` | `src/loader.cpp` + hot-swappable `src/core.cpp`; `src/latewarp.*` wraps the runtime. Probe stage: read its `AGENTS.md` |

Start with `docs/`: `frame-warp.md` is what the runtime needs and does,
`how-it-works.md` the method every game follows, `pitfalls.md` every bug met by
symptom, `death-stranding-2.md` what is known about that game. Then read the game's
`README.md` and `AGENTS.md`. Keep the README in step with user-visible changes, and
the docs with anything learnt.

## Build

- Run the `build_dev.bat` in the folder you are changing (`build_dev.bat core`
  builds only the core and is safe while the game runs). `build_release.bat` makes
  the release. Output goes to the folder's `build/`.
- `SDK` must point at a folder with `reshade\include`, `imgui` (1.92.5) and
  `ngx` (the NGX headers plus `libs\nvsdk_ngx_d.lib`). Unset, it falls back to an
  `external/` folder.
- Run batch files as `cmd //c '.\build_dev.bat'`.
- There are no automated unit tests. A clean build proves only that it compiles.
  Behaviour is verified in the running game, by the add-on's `ds2fw.log` in the
  game folder and by what the user sees. Report in-game behaviour as unverified
  until one of those confirms it. A warp that looks right in a still frame proves
  nothing: judge it while turning.

## Hot swap (the update-without-restart feature)

- `src/loader.cpp` and `src/host.h` are the stable boundary. Changing either needs
  a game restart. Keep them small and put work in `src/core.cpp`.
- The loader runs a copy of `ds2fw_core.dll` from `ds2fw_loaded\`. Within 30
  frames of the file's timestamp changing it calls `stop` on the old core and
  `start` on the new one. Old copies stay mapped until exit.
- `stop` must release everything the core made on the GPU, NGX included, and wait
  for the queue first once the core records work. Otherwise the next copy starts
  on top of it.
- State a core must keep across a swap goes in `Host` (`Persistent`, `Metadata`).
  The loader tracks every resource's description so a core that starts mid-game
  knows what exists.
- Callbacks run on any thread. No D3D, ImGui or core call while a metadata or core
  mutex is held. Never keep a mapped pointer after Unmap.
- Install a core with `tools\install_dev.ps1 -CoreOnly`; it copies to a temporary
  name and renames, so the loader never sees half a file.

## Reverse engineering

- Passes are identified by a hash of shader bytecode and by resource size, format
  and bind counts. The core's overlay and `ds2fw-probe.txt` list them.
- Delete each capture as soon as it is no longer needed: probe files, pass dumps
  (`*_capture\`), screenshots and the images made from them. Keep only what the
  user asked to keep.
- Use `pyghidra`, not `capstone`, for disassembly and decompilation.

## Rules that hold for every game

- Do not patch game code or defeat protection. The add-ons observe and change
  draw calls through ReShade and write checked data values in their own process.
- Single-player. Never ship a build that is meant for online or anti-cheat games.
- Frame Warp output replaces the picture the player sees: if inputs are missing
  or wrong, **pass the game's own picture through untouched** rather than showing
  a bad warp. A failed evaluation must never leave a black or stale frame.
- Do not warp the HUD. It is composed after the warp or taken from the game's own
  final image.
- **F8** toggles Frame Warp on and off in every add-on. Before binding another
  shortcut, check which keys the existing add-ons use.
- Every add-on with keyboard shortcuts offers a persistent **Enable hotkeys**
  checkbox near the bottom of its overlay. Turning it off disables every
  shortcut; overlay controls keep working. Keep tracking key releases while
  disabled so re-enabling does not trigger a held key.
- Say what was tested in the game and what was not. A release the user has not
  played is a pre-release.
- Play offline: add-ons in an online game are at the player's own risk.

## What stays out of git

- `nvngx_latewarp.dll`, every other NVIDIA file, and the SDK folder: users and
  builders fetch them from the vendors. The runtime comes from the user's own
  Steam library; this repository never redistributes it.
- Game shader bytecode and disassembly (`*.cso`, `*.asm`): not ours to publish,
  including as excerpts in docs or commit messages. Hashes are fine.
- Probe files, captures, game folders and local paths in scripts.

## Commits and releases

Conventional Commits (`feat:`, `fix:`, `docs:`), with the game named in the
subject when the change is specific to one.

Releasing, tagging or anything on Nexus Mods: read
`.agents/skills/release/SKILL.md` first. The Nexus API key in `.env` is never
printed, logged or committed, and goes only to `api.nexusmods.com`.
