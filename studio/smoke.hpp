#pragma once
// Smoke on a grid: a file of density and ready-lit colour, read from $PRISMA_SMOKE and added up along every ray.
// The light inside the smoke is worked out by whoever writes the grid; the renderer only integrates it (absorption and
// emission), so the smoke costs little and adds almost no noise. Shadow rays are dimmed by it too. Without the variable
// nothing changes.
//
// File: "SMK1", int32 nx ny nz, float32 lo[3] (metres), float32 cell (metres), then nz*ny*nx times
// float32 r g b (linear radiance of fully opaque smoke) and sigma (per metre). x runs fastest.
// "SMK2" is smoke that the renderer lights itself: r g b is then the share of light each colour scatters, and one more
// float32 after the cell says how far forward (-1 to 1, 0 is every way alike). Only the GPU draws it.
#include <prisma/math.hpp>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace workbench {
using namespace prisma;
struct Smoke {
  static constexpr float unit = 10; // the renderer's world is in decimetres
  int n[3] = {0, 0, 0};
  V lo, hi;
  float cell = 0, forward = 0;
  bool lit = false; // by the renderer, not beforehand
  std::vector<std::array<float, 4>> data; // colour, sigma per world unit
  explicit operator bool() const { return !data.empty(); }

  void load() {
    const char *path = std::getenv("PRISMA_SMOKE");
    if (!path || !*path)
      return;
    std::ifstream in(path, std::ios::binary);
    char tag[4];
    float head[4];
    if (!in.read(tag, 4))
      throw std::invalid_argument("PRISMA_SMOKE: not a smoke grid");
    lit = !std::memcmp(tag, "SMK2", 4);
    if ((!lit && std::memcmp(tag, "SMK1", 4)) || !in.read(reinterpret_cast<char *>(n), 12) ||
        !in.read(reinterpret_cast<char *>(head), 16) ||
        (lit && !in.read(reinterpret_cast<char *>(&forward), 4)) || !(std::abs(forward) < 1))
      throw std::invalid_argument("PRISMA_SMOKE: not a smoke grid");
    for (int k : n)
      if (k < 2 || k > 512)
        throw std::invalid_argument("PRISMA_SMOKE: bad grid size");
    data.resize(size_t(n[0]) * n[1] * n[2]);
    if (!in.read(reinterpret_cast<char *>(data.data()), std::streamsize(data.size() * 16)))
      throw std::invalid_argument("PRISMA_SMOKE: short file");
    cell = head[3] * unit;
    lo = V(head[0], head[1], head[2]) * unit;
    hi = lo + V(float(n[0]), float(n[1]), float(n[2])) * cell;
    for (auto &v : data)
      v[3] /= unit;
  }
  std::array<float, 4> at(V p) const {
    const float g[3] = {(p.x - lo.x) / cell - .5f, (p.y - lo.y) / cell - .5f, (p.z - lo.z) / cell - .5f};
    int i[3];
    float f[3];
    for (int k = 0; k < 3; ++k) {
      i[k] = std::clamp(int(floorf(g[k])), 0, n[k] - 2);
      f[k] = std::clamp(g[k] - float(i[k]), 0.f, 1.f);
    }
    std::array<float, 4> out{};
    for (int c = 0; c < 8; ++c) {
      const float w = (c & 1 ? f[0] : 1 - f[0]) * (c & 2 ? f[1] : 1 - f[1]) * (c & 4 ? f[2] : 1 - f[2]);
      const auto &v = data[(size_t(i[2] + (c >> 2)) * n[1] + i[1] + ((c >> 1) & 1)) * n[0] + i[0] + (c & 1)];
      for (int k = 0; k < 4; ++k)
        out[k] += w * v[k];
    }
    return out;
  }
  bool span(const Ray &ray, float tmax, float &a, float &b) const {
    a = 0;
    b = tmax;
    for (int k = 0; k < 3; ++k) {
      if (std::abs(ray.d[k]) < 1e-9f) {
        if (ray.o[k] < lo[k] || ray.o[k] > hi[k])
          return false;
        continue;
      }
      float t0 = (lo[k] - ray.o[k]) / ray.d[k], t1 = (hi[k] - ray.o[k]) / ray.d[k];
      if (t0 > t1)
        std::swap(t0, t1);
      a = max(a, t0);
      b = min(b, t1);
    }
    return a < b;
  }
  // Light given off towards the start of the ray; `through` is the share of what lies behind that still arrives.
  // `touched` gains the smoke's bit when any of it lies on the ray.
  static constexpr uint64_t bit = uint64_t(1) << 63;
  V march(const Ray &ray, float tmax, float jitter, float &through,
          uint64_t *touched = nullptr) const {
    through = 1;
    V got;
    float a, b;
    if (!span(ray, tmax, a, b))
      return got;
    const float step = cell * .8f;
    for (float t = a + step * jitter; t < b; t += step) {
      const auto v = at(ray.at(t));
      if (v[3] <= 1e-4f)
        continue;
      if (touched)
        *touched |= bit;
      const float hold = 1 - expf(-v[3] * step);
      got += V(v[0], v[1], v[2]) * (through * hold);
      through *= 1 - hold;
      if (through < .01f) {
        through = 0;
        break;
      }
    }
    return got;
  }
  float transmit(const Ray &ray, float tmax, float jitter, uint64_t *touched = nullptr) const {
    float a, b, depth = 0;
    if (!span(ray, tmax, a, b))
      return 1;
    const float step = cell * 2;
    for (float t = a + step * jitter; t < b; t += step)
      depth += at(ray.at(t))[3];
    if (touched && depth > 0)
      *touched |= bit;
    return expf(-depth * step);
  }
};
} // namespace workbench
