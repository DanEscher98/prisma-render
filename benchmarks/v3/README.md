# Engine v3 · quality against time

What changed since the previous Photoreal worker (`7aebc6d`), measured on the
three [Espresso V2](../espresso/photo/README.md) shots.

## Same pixels, less time

The eight-wide BVH, shadow rays before BSDF evaluation and an AVX2 noise field
change no pixel. Frames were 256 × 256 at 16 samples on four threads; each
figure is a median of three alternating runs. All images were byte-identical.

| Build | morning | studio | macro |
| :--- | ---: | ---: | ---: |
| AVX2, EPYC 7413, GCC 13.3 | 1.42× | 1.36× | 1.63× |
| AVX2, EPYC Milan VM, GCC 15.2 | 1.26× | 1.37× | 1.71× |
| Same VM, `make tuned` | 1.37× | 1.43× | 2.27× |

The SSE2 build (`make ARCH=`) gained 1.17× to 1.33× from the wide tree alone at
192 × 192. The arm64 path returns the same hits under QEMU; it has **not** been
timed on real arm64 hardware.

## Quality for a time budget

1024 × 1024 on 16 threads of an EPYC 7413, `make tuned`. `before` is the
previous revision. Each cell shows seconds and PSNR against a separate
high-sample reference with other random seeds. Higher dB is closer. Times
include denoising and film but not scene setup. The machine was shared, so
expect several percent of timing noise.

| Setting | Samples | morning (s · dB) | studio (s · dB) |
| :--- | ---: | ---: | ---: |
| before | 128 | 16.08 · 37.4 | 29.21 · 37.0 |
| same settings | 128 | 9.66 · 37.4 | 17.95 · 37.0 |
| detail | 128 | 10.05 · 37.5 | 17.77 · 37.2 |
| blue+oidn 4 | 4 | 1.04 · 32.4 | 1.31 · 32.2 |
| blue+oidn 8 | 8 | 1.23 · 34.0 | 1.90 · 33.6 |
| blue+oidn 12 | 12 | 1.62 · 34.9 | 2.43 · 34.4 |
| blue+oidn 16 | 16 | 1.95 · 35.5 | 2.88 · 35.0 |
| blue+oidn 32 | 32 | 3.38 · 36.8 | 5.67 · 36.2 |
| blue+oidn 64 | 64 | 6.56 · 38.0 | 16.91 · 37.4 |
| adaptive+oidn | 256 | 11.62 · 38.4 | 15.30 · 37.9 |

`blue+oidn` is `{"blue_noise": true, "oidn": true}` with Open Image Denoise
2.5.1. PSNR rewards low noise; it does not measure realism, and a denoiser can
remove real texture at 4 to 8 samples. Compare your own shot before choosing.

- Adaptive sampling did not beat uniform sampling by more than 0.4 dB at equal
  time. It is a way to stop at a quality, not a speed-up.
- Blue noise alone added 0 to 0.8 dB, and costs 5 to 20% more time.

## Rays per second against Embree

One EPYC 7413 thread, one ray per call, identical rays. Embree 4.5.0 used its
high-quality builder. `make bench-embree EMBREE=/path/to/embree` repeats it.
Millions of rays per second, Prisma / Embree:

| Rays | morning | studio | macro |
| :--- | ---: | ---: | ---: |
| Camera, closest hit | 15.1 / 14.5 | 15.2 / 14.0 | 5.24 / 5.79 |
| Bounce, closest hit | 4.68 / 5.87 | 4.42 / 5.65 | 3.88 / 4.84 |
| Camera, any hit | 18.5 / 20.0 | 18.2 / 20.0 | 6.90 / 11.3 |
| Bounce, any hit | 5.16 / 7.20 | 4.87 / 7.09 | 4.28 / 6.60 |

Embree is still faster on shadow and bounce rays. Three of about 660,000
closest distances differed by more than 0.1%, on grazing edges.

## Reproduce

```sh
make tuned
python3 -m pip install numpy
PRISMA_OIDN=/path/to/libOpenImageDenoise.so.2 \
  python3 benchmarks/v3/bench.py out/v3 --before /path/to/previous/build/studio
python3 benchmarks/v3/report.py out/v3/results.json
```
