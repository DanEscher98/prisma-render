# Prisma Engine

Prisma is an experimental, header-only **C++20 CPU renderer** for product images.
It renders triangle meshes offline without a GPU, browser or external graphics engine.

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

## More rendering tests

| [Coins · glass dispersion](benchmarks/lab01/README.md#coins) | [Mist · point shadows](benchmarks/lab01/README.md#mist-and-flow) | [Flow · motion](benchmarks/lab01/README.md#mist-and-flow) |
| :---: | :---: | :---: |
| ![Three tilted glass discs with colored rims](benchmarks/lab01/images/prisma-1.png) | ![A dense cloud with a shadowed center](benchmarks/lab01/images/prisma-2.png) | ![A flowing sheet of fine particles](benchmarks/lab01/images/prisma-3.png) |

[Compare all four Lab 01 scenes with Cycles](benchmarks/lab01/README.md) · [Water simulation](benchmarks/lab01/README.md#water-impact) · [Fiber rendering](benchmarks/lab01/README.md#ruby-and-fibers)

## First render

Use Git, GNU Make and a C++20 compiler with thread support.
[Setup for Linux, macOS and Windows](docs/setup.md).

```sh
git clone --branch dev https://github.com/Mdx2025/prisma-render.git
cd prisma-render
make check
```

The test renders a 32 × 32 scene with one and three workers. A pass means
`build/single.ppm` and `build/multi.ppm` are byte-for-byte identical.

[Write your first scene](docs/scenes.md) · [Render Berry POP as PNG](docs/berry-pop.md) · [Tests and troubleshooting](docs/testing.md)
