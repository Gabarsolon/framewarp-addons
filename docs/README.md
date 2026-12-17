# Notes on Frame Warp add-ons

What we know about running NVIDIA Reflex 2 Frame Warp in games that never had it.
Written down so the next game starts from this, not from nothing.

| Page | What is in it |
|---|---|
| [frame-warp.md](frame-warp.md) | What Frame Warp is, what it needs per frame, what it does not do, where the runtime comes from |
| [how-it-works.md](how-it-works.md) | The method a game follows, and how the hot-swap loader works |
| [death-stranding-2.md](death-stranding-2.md) | Death Stranding 2: what is known, what is not, the staged plan |
| [pitfalls.md](pitfalls.md) | Everything that went wrong, by symptom, with the cause |

How sure to be: a line is **confirmed** when a person saw it in the running game or
a measurement shows it. **Suspected** means reasoned, read from someone else's
write-up or seen once. Where the text does not say, it is confirmed. Almost
everything about Frame Warp's internals here is **second-hand**: it comes from
chasmlol's reading of `nvngx_latewarp.dll`, not from our own capture. Everything
was done on one PC (RTX 5060 Laptop, 2560x1440), so other cards, resolutions and
game builds are untested.

What is not here: game shader bytecode or disassembly (not ours to publish) and
any NVIDIA binary.
