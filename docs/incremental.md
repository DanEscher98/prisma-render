# Trace again only what changed

`--film DIR` keeps the samples of a finished Photoreal frame. When the same view
of the same set is rendered again with a character moved, added or taken away,
only the pixels that this changes are traced. CPU only.

```sh
./prisma render f0420.gltf --photo photo.json --out out/f0420.png --film out/film
```

## Say what moves

Mark the nodes that may change. Everything else is the set.

```json
{"name": "mime", "mesh": 2, "extras": {"prisma_mover": "mime"}}
```

A mark covers the nodes below it. Several nodes may share a name: they are one
mover. A smoke grid (`$PRISMA_SMOKE`) is a mover without a mark. The light of
glowing movers is sampled apart from that of the set, so marking them changes
the noise of the picture, not its light. It also costs time: one glowing ring in
a small room made whole frames about 45% slower once marked, and nearly all of
the picture was traced again. Leave what glows unmarked: it is then part of the
set, and characters beside it are still reused.

## Lights that change

```json
{"name": "lamp", "emissiveFactor": [1, 0.8, 0.5], "extras": {"prisma_light": [7, 5.6, 3.8]}}
```

The mark on a glowing material is its light at full strength. With `--film` the
lamp is traced at that, its share of every pixel is kept apart, and the strength
and colour the material really has are applied to the finished sums. Another
strength, a flicker or a lamp turned off then traces nothing, and works together
with movers. Without `--film` the mark does nothing.

- Eight materials at most; later ones count as the set. Each gets a share of the
  light samples even when faint, so mark only what may change.
- A colour the reference lacks (a 0) cannot be brought back: such a light is
  traced as it is. So is every light with `noise` or vapor.
- Each costs 20 bytes a pixel in the film, and 4 more once.
- Only a film's picture may be compared with another film's: the lamps are
  sampled apart, so its noise is not that of a render without `--film`. A lamp
  brighter than `sample_clamp` (10) is also slightly brighter with a film (at 40, 2% more light),
  because its samples are not clipped.
- `ev`, `tonemap`, `glare` and the denoiser act on finished sums too: a film
  serves any value of them. The report lists the gains as `dimmed`.

One room at 320 px and 16 samples, RMS error (of 255) against 256 samples,
relit and rendered directly: lamp at 15%, 3.4 and 3.4; red, 5.2 and 5.0; lamp off
and the window 140 times brighter, 9.3 and 8.0. A large hall with its lamps halved:
9.3 and 9.7, in 0.24 s instead of 11.8 s.

## What is reused

- The film is `DIR/<name of --out>.film`, about 70 bytes for each pixel traced. It ends
  with a checksum: a damaged film is refused, and drafts that a killed engine
  left are removed after an hour.
- A film serves any frame with the same camera, width, samples, recipe, engine
  and set, all compared by content. With a camera that stands still, one frame
  is therefore the base of the next.
- Any other film is ignored and the frame rendered whole. That is never an error.
- `noise`, shutter slices, vapor and `caustics` always render whole, and keep no
  film. Rectangular frames work like square ones.

The JSON line reports it: `"film": {"base": "f0420", "changed": ["mime"],
"traced": 28500, "reused": 101100, "pilot": 4, "saved": true}`. A `note` says why a
base was refused. `--film-mask OUT.png` draws the traced pixels in white.

## How exact it is

Without `--film` nothing changes. With it, a traced pixel is that of a full
render, bit for bit. Whether a pixel is traced is decided by a pilot: the first
samples of the new scene, compared with the same samples of the old one. Each
lamp's light is compared apart, so what a strong lamp hides does not appear when
it is turned off. Around a mover that the pilot saw, the camera rays of all the
samples are looked at, so wires, threads and rims leave no ghost. A thin mover
that no pilot sample meets within 8 pixels can still be missed.

| Photo setting | Meaning |
| --- | --- |
| `reuse_tolerance` | Change of light around a pixel, as a share of the light there, below which it is reused. Default 0.02. `0` traces every pixel a changed mover ever touched: slower, and exact when a mover is only taken away. |
| `reuse_pilot` | Samples in the pilot, default 4. More find fainter changes and cost more. |
| `reuse_grow` | Pixels around each one that are judged together, default 4. |

Surfaces that lie exactly on each other may resolve differently once something
else in the scene changes. Keep sets free of them.

## What to expect

Measured on a shared 8-core machine, 28 samples unless said, one worker for each frame:

| Case | Traced | Time |
| --- | --- | --- |
| Large hall, one figure moved half a second, 360 px | 22% | 52 s to 19 s |
| The same, `reuse_tolerance` 0, 200 px | 87% | 5% less |
| Camera standing still, a figure moving, each next frame, 200 px | 15 to 18% | about half |
| A glowing creature in view moved, 200 px | 65% | no gain |
| Small room, still camera, 48-frame clip of a figure acting, 480 px, 16 samples | 24% | 18 s to 9 s a frame |
| The same room, camera moving, clip rendered again with another gesture | 19% | 80 s to 32 s for 24 frames |

In the first case the light left over in 8 x 8 pixel patches was under 1% for 95%
of them. Two full renders with different seeds differed by 29% there. Light that
moves reaches most of what the camera sees, so expect little from it.

`make check-incremental` checks all of this on a small hall it writes itself,
with thin and faint movers, damaged films, engines side by side and random
changes. Name a case to run it alone: `python3 tests/check_incremental.py thin`.
