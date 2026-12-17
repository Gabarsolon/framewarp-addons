---
name: framewarp-symptoms
description: Diagnose a picture, latency or stability symptom in a Frame Warp add-on. Use when the warped view smears, slides, ghosts, overshoots, does nothing, or the game freezes or crashes with the add-on loaded.
---

# Frame Warp symptoms

1. Look the symptom up in `docs/pitfalls.md`, then in `docs/<game>.md` ("Met on
   the way"). A match names a cause to test, not a confirmed cause.
2. Pin the reference: the same scene with Frame Warp off (F8), same base frame
   rate, same frame-generation setting. Record base fps, multiplier, draw ahead,
   input delay and whether it is a stick or a mouse with every report.
3. Check the log first: `ds2fw.log` shows NGX status, feature creation and every
   failed evaluation. A failed evaluation must have passed the game's own picture
   through; if it did not, that is the bug.
4. Separate the inputs. Feed the runtime rendered = newest camera: the picture
   must not change. Feed a fixed known rotation: the picture must move by that
   amount. Only then judge the extrapolated camera.
5. Change one input at a time until one change flips the symptom. Prove the
   output reaches the screen with a temporary tint.
6. Verify in the running game while turning. A still frame proves nothing. Report
   appearance as unverified until the user confirms it.

Done: the user's scene looks right while turning, and the cause is written down
(`docs/pitfalls.md` if another game could hit it, else `docs/<game>.md`).

## Where each kind of fault usually sits

| Looks like | First suspects |
|---|---|
| Nothing changes | rendered and newest camera equal, depth direction, output not the presented image |
| HUD moves | HUD in the colour input; pre-HUD copy taken too late |
| Character slides, orbit wobble | rotation-only target camera on an orbit camera |
| Overshoot after stopping | draw-ahead too high |
| Edge smear | base fps too low, input delay 0, no edge blur |
| Outlines with frame generation | generated frames warped with the wrong camera timing |
| Hitch on a core swap | `stop` waits on the GPU, NGX shut down while work is in flight |
