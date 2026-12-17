#pragma once
#include "studio.hpp"
#include <atomic>
#include <fstream>
#include <string>
#include <thread>

namespace prisma {
inline unsigned char printChannel(float x) {
  // Toe and shoulder in scene-linear light; transform to sRGB once.
  x = max(x, 0.f);
  if (x > .56f)
    x = 1 - .44f * expf(-((x - .56f) / .44f));
  float srgb = x < .0031308f ? 12.92f * x : 1.055f * powf(x, 1 / 2.4f) - .055f;
  return std::clamp(int(255 * srgb + .5f), 0, 255);
}
inline void save(const std::vector<V> &linear, int w, int h, const std::string &path) {
  std::ofstream out(path, std::ios::binary);
  out << "P6\n" << w << " " << h << "\n255\n";
  for (int i = 0; i < w * h; i++) {
    V c = linear[i];
    for (int j = 0; j < 3; j++)
      out.put(printChannel(c[j]));
  }
  out.close();
  if (!out)
    throw std::runtime_error("cannot write " + path);
}

// Orthographic square frame. Build the mesh before constructing the studio.
inline void render(const Mesh &scene, const Studio &studio, V bg, float span, int width, int spp,
                   int workers, const std::string &path) {
  if (width < 1 || width > 8192 || spp < 1 || spp > 4096 || workers < 1 || workers > 128)
    throw std::out_of_range("outside render limits");
  const int height = width;
  const float scale = span / width;
  std::vector<V> linear(width * height);
  std::atomic<int> row = 0;
  auto work = [&]() {
    for (int y; (y = row++) < height;) {
      for (int x = 0; x < width; x++) {
        int index = y * width + x;
        V sum;
        for (int j = 0; j < spp; j++) {
          Samples s{hash32(index), j};
          Ray r{{(x + s.at(0) - width * .5f) * scale, (height * .5f - y - s.at(1)) * scale, 5},
                {0, 0, -1}};
          Hit hit = scene.trace(r);
          V light = studio.trace(r, hit, s, bg);
          sum += vmin(light, 10);
        }
        linear[index] = sum / float(spp);
      }
    }
  };
  std::vector<std::jthread> pool;
  for (int i = 1; i < workers; i++)
    pool.emplace_back(work);
  work();
  for (auto &t : pool)
    t.join();
  for (V c : linear)
    if (!std::isfinite(c.x + c.y + c.z))
      throw std::runtime_error("non-finite radiance");
  save(linear, width, height, path);
}
} // namespace prisma
