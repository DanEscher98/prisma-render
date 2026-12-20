# Prisma Engine

Prisma is an experimental, header-only **C++20 CPU renderer** for product images.
Build a triangle mesh, define its surface and lighting in code, and render a square
image offline. The core needs no GPU, browser, asset server or other graphics engine.

| Berry POP · Raspberry | Berry POP · Strawberry |
| :---: | :---: |
| ![Glossy raspberry with translucent red lobes on pink](examples/berry-pop/reference/F000.png) | ![Red gel strawberry with gold seeds and green leaves on pink](examples/berry-pop/reference/F001.png) |
| 401,256 triangles · frame 0 | 324,644 triangles · frame 1 |

These are the actual 640 × 640 CPU regression images, rendered at 12 samples per pixel.
The renderer generates both from geometry; it never reads the reference PNGs.

[Setup by OS](docs/setup.md) · [Write a scene](docs/scenes.md) · [Tests and troubleshooting](docs/testing.md) · [Néctar benchmark](benchmarks/nectar/README.md)

## First render

Start with Git, GNU Make and a C++20 compiler with thread support.
Use a POSIX shell; on Windows use [WSL](docs/setup.md#windows).
This repository is private, so authenticate with a GitHub account that has read access.

```sh
git clone --branch dev https://github.com/Mdx2025/prisma-render.git
cd prisma-render
make check
```

Expect `PASS: BVH, masks, normals, PPM and thread determinism`. The test renders
a 32 × 32 scene twice and compares the files. For a larger image, try the
[standalone triangle](docs/scenes.md) or render the fruit below.

## Render Berry POP

Add Node.js 24, pnpm 11 and Python 3.9+ for the example. Node and Three.js
0.180.0 export geometry; C++ computes the image; Python packages the RGB bytes
as PNG without changing them. Run all commands from the repository root.

```sh
pnpm --dir examples/berry-pop install --frozen-lockfile --ignore-scripts
make check-demo
```

Open `out/F000.png` and `out/F001.png`. Expect an **exact RGB match** for both on
a matching toolchain. Use `make demo` to render without comparing. Once the
executable and meshes exist, choose individual frames and quality settings:

```sh
# Fast strawberry close-up → out/F001-macro.png
python3 examples/berry-pop/render.py --width 320 --spp 4 --macro 1

# Full frames → out/full/F000.png and out/full/F001.png
python3 examples/berry-pop/render.py --out out/full --width 1536 --spp 40 --threads 8 0 1
```

| Argument | Default | Accepted values |
| --- | --- | --- |
| Frame IDs | Required | 0 (raspberry), 1 (strawberry), or both |
| `--width` | 1280 | 64–8192 pixels, multiple of 16 |
| `--spp` | 8 | 1–4096 camera samples per pixel |
| `--threads` | 4 | 1–128 workers |
| `--out` | `out` | Output directory; matching filenames are replaced |
| `--macro` | Off | Tighter framing; adds `-macro` to the filename |

## Explore the shapes in 3D

After installing the example dependencies, build the optional WebGL 2 viewer.
It uses the same geometry generators but approximates the shading in real time.
**Use the CPU PNGs, not browser screenshots, to judge the offline renderer.**

```sh
make preview
python3 -m http.server 8000 --bind 127.0.0.1 --directory build/preview
```

Open [the local viewer](http://127.0.0.1:8000/) in a browser. Try
[original lighting on the raspberry](http://127.0.0.1:8000/?light=original#raspberry)
or [strawberry macro](http://127.0.0.1:8000/#macro). Stop the server with Ctrl+C.

![Interactive strawberry preview with fruit selector, HDR light and camera controls](docs/viewer.png)

- Drag to rotate. Scroll or pinch to zoom around a point (50–500%).
- Pan with two fingers, Shift-drag or the Pan button. Double-click to reset.
- Focus the canvas for arrow keys, Shift+arrows, +/− and 0.
- Switch lighting without losing the camera pose. The HDR studio uses a
  procedural 256 × 128 environment, not a photograph.

## Néctar · one raspberry, two renderers

| Blender Cycles · 31.045 s | Prisma Lab · 12.226 s |
| :---: | :---: |
| [![Cycles raspberry with a glossy upper rim and visible fibers](benchmarks/nectar/results/cycles.png)](benchmarks/nectar/results/cycles.png) | [![Prisma Lab raspberry with granular highlights and deep red shadows](benchmarks/nectar/results/prisma.png)](benchmarks/nectar/results/prisma.png) |

Each image comes from the median **complete run**, from an empty configured
scene to a saved PNG. Both paths used 310,859 triangles, 1080 × 1080 pixels,
24 samples per pixel and four CPU threads on the same AMD EPYC-Milan.

| Stage (seconds) | Blender Cycles 5.2.3 LTS | Prisma Lab |
| --- | ---: | ---: |
| Generation and remaining setup | 0.135 | 0.094 |
| Mesh assembly | 0.923 | 0.130 |
| Render and save | 29.987 | 12.002 |
| **Total** | **31.045** | **12.226** |

The Lab snapshot includes a specialized lens and raspberry shader **not present
in the base library**. Materials, lighting and work per sample differ. The images
show those differences; these times do not establish a general speedup at equal
quality. [Inspect all six runs, earlier controls and reproduction commands](benchmarks/nectar/README.md).

## Where to start in the code

| Task | Source |
| --- | --- |
| Follow a complete scene from mesh to image | [Berry POP](examples/berry-pop/main.cpp) |
| Understand vectors, optics and deterministic sampling | [math.hpp](include/prisma/math.hpp) |
| Build a bounding volume hierarchy (BVH) and trace rays | [mesh.hpp](include/prisma/mesh.hpp) |
| Change area lights, occlusion, reflections and gel transmission | [studio.hpp](include/prisma/studio.hpp) |
| Follow the orthographic camera, thread pool and PPM output | [render.hpp](include/prisma/render.hpp) |
| Reuse the browser camera | [camera.mjs](viewer/camera.mjs) |

Work from `dev` and open pull requests back to `dev`. The `main` branch is for
approved releases. On MDX fleet hosts, use `test-remote` for builds and tests
as described in the [verification recipe](.claude/skills/verify/SKILL.md).
