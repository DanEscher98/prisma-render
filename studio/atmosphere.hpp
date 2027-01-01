#pragma once
#include "scene.hpp"
#include <prisma/photoreal.hpp>
#include <prisma/radiance.hpp>

namespace workbench {
// A clear daytime sky and its sun, from single scattering in a spherical
// atmosphere (Nishita et al. 1993) with Rayleigh, aerosol and ozone layers.
// Sun and sky share one unit, so their ratio and the red of a low sun follow
// from the elevation instead of being chosen.
struct Sky {
  static constexpr float radiance = 4.6f; // solar irradiance above the air
  V toSun, irradiance; // direction to the sun and what arrives on a facing surface
  float cosine = 1, solid = 0; // angular radius and solid angle of the disc
  float haze;
  Sky(float azimuth, float elevation, float strength, float size, float haze) : haze(haze) {
    const float a = rad(azimuth), e = rad(elevation);
    toSun = {cosf(e) * sinf(a), sinf(e), cosf(e) * cosf(a)};
    const double half = double(size) * .5 * 3.141592653589793 / 180;
    cosine = float(std::cos(half));
    solid = float(2 * 3.141592653589793 * 2 * std::pow(std::sin(half * .5), 2));
    irradiance = vexp(-depth(origin(), toSun)) * (radiance * strength);
  }
  V disc() const { return irradiance / solid; }

  // Distances in km. Densities fall with height; ozone is a layer at 25 km.
  static constexpr float ground = 6360, top = 6420;
  static V origin() { return {0, ground + .2f, 0}; }
  static V rayleigh() { return {5.8e-3f, 13.5e-3f, 33.1e-3f}; }
  static V ozone() { return {.65e-3f, 1.881e-3f, .085e-3f}; }
  float mie() const { return 2.0e-3f * haze; }
  struct Air {
    float molecules, dust, ozone;
  };
  static Air air(V p) {
    const float h = max(0.f, length(p) - ground);
    return {expf(-h / 8), expf(-h / 1.2f), max(0.f, 1 - abs(h - 25) / 15)};
  }
  static float exit(V o, V d) {
    const float b = dot(o, d), c = dot(o, o) - sq(top);
    return -b + sqrtf(max(0.f, sq(b) - c));
  }
  static bool buried(V o, V d) {
    const float b = dot(o, d), c = dot(o, o) - sq(ground);
    return b < 0 && sq(b) - c > 0;
  }
  V extinction(Air a) const {
    return rayleigh() * a.molecules + V(mie() * 1.11f * a.dust) + ozone() * a.ozone;
  }
  V depth(V o, V d) const {
    if (buried(o, d))
      return V(1e3f);
    constexpr int steps = 12;
    const float step = exit(o, d) / steps;
    V sum;
    for (int i = 0; i < steps; ++i)
      sum += extinction(air(o + d * ((i + .5f) * step)));
    return sum * step;
  }
  V scattered(V d) const {
    const V o = origin();
    const float end = exit(o, d), c = dot(d, toSun);
    const float g = .76f, clear = 3 / (16 * pi) * (1 + sq(c)),
                dusty = 3 / (8 * pi) * (1 - sq(g)) * (1 + sq(c)) /
                        ((2 + sq(g)) * powf(1 + sq(g) - 2 * g * c, 1.5f));
    constexpr int steps = 24;
    V through(1), sum;
    float before = 0;
    for (int i = 0; i < steps; ++i) {
      // Short steps near the ground, where the air is dense.
      const float after = end * sq((i + 1.f) / steps), step = after - before;
      const V p = o + d * (before + step * .5f);
      const Air a = air(p);
      const V slab = vexp(-extinction(a) * step);
      const V light = vexp(-depth(p, toSun));
      const V source = rayleigh() * (a.molecules * clear) + V(mie() * a.dust * dusty);
      sum += through * light * source * step * .5f * (V(1) + slab);
      through = through * slab;
      before = after;
    }
    return sum * radiance;
  }
  // Panorama texels: sky above the horizon, a hazy ground below it.
  photo::Panorama panorama(float strength, V soil) const {
    constexpr int w = 512, h = 256;
    std::vector<V> pixels(w * h);
    detail::parallelRows(h / 2, defaultWorkers(), [&](int y) {
      for (int x = 0; x < w; ++x) {
        const float theta = pi * (y + .5f) / h, phi = ((x + .5f) / w - .5f) * tau;
        const V d{sinf(theta) * sinf(phi), max(.004f, cosf(theta)), sinf(theta) * cosf(phi)};
        pixels[y * w + x] = scattered(unit(d)) * strength;
      }
    });
    V horizon, dome;
    for (int y = 0; y < h / 2; ++y)
      for (int x = 0; x < w; ++x) {
        const float theta = pi * (y + .5f) / h;
        dome += pixels[y * w + x] * (sinf(theta) * cosf(theta) * (pi / h) * (tau / w));
      }
    const V bounce = soil * (dome + irradiance * max(0.f, toSun.y)) * (1 / pi);
    for (int y = h / 2; y < h; ++y)
      for (int x = 0; x < w; ++x) {
        const float down = -cosf(pi * (y + .5f) / h);
        pixels[y * w + x] = mix(bounce, pixels[(h / 2 - 1) * w + x], expf(-down * 22));
      }
    return photo::Panorama(w, h, std::move(pixels), 0);
  }
};

// Dust in the air of the scene: a homogeneous medium in a box. Every segment
// gathers light at one point inside it, which draws light shafts cleanly, and
// a share of the paths also scatters there for the higher orders.
// Curved space over the flat coordinates of the scene: lengths are multiplied by exp(phi), angles stay. Light takes the
// shortest way, which bends by the part of grad(phi) across it. Only the GPU follows it (bend() in photo.wgsl).
struct Space {
  // Around `center`, in `radius` (world units): 1 is hyperbolic (Poincare's ball), phi = log(2 / (1 - r2 / R2)),
  // and 2 spherical (stereographic), phi = log(2 / (1 + r2 / R2)).
  int model = 0;
  V center;
  float radius = 1;
  struct Lump { // phi = strength * (1 - r2 / radius2)^3 inside, and exactly 0 outside
    V center;
    float radius, strength;
  };
  std::vector<Lump> lumps;
  explicit operator bool() const { return model || !lumps.empty(); }
};
struct Haze {
  float density = 0; // extinction per scene unit
  V color{1};
  float g = 0;
  Box box;
  struct Puff {
    V center;
    float radius, extinction;
  };
  std::vector<Puff> puffs;
  explicit operator bool() const { return density > 0 || !puffs.empty(); }
  // Entry and exit of the ray, or an empty span.
  bool span(const Ray &ray, float t, float &from, float &to) const {
    from = 0;
    to = t;
    for (int k = 0; k < 3; ++k) {
      const float d = ray.d[k], o = ray.o[k];
      if (abs(d) < 1e-9f) {
        if (o < box.lo[k] || o > box.hi[k])
          return false;
        continue;
      }
      const float a = (box.lo[k] - o) / d, b = (box.hi[k] - o) / d;
      from = max(from, min(a, b));
      to = min(to, max(a, b));
    }
    return to > from;
  }
  // Integrate each compact parabolic density kernel over its clipped chord.
  // The same optical depth drives both shadow extinction and event sampling.
  float optical(const Ray &ray, float a, float b) const {
    float sum = density * (b - a);
    for (auto puff : puffs) {
      V q = puff.center - ray.o;
      float t = dot(q, ray.d);
      V offset = q - ray.d * t;
      float r2 = puff.radius * puff.radius, chord = r2 - dot(offset, offset);
      if (chord <= 0)
        continue;
      float s = sqrtf(chord), lo = max(-s, a - t), hi = min(s, b - t);
      if (lo < hi)
        sum += puff.extinction * (hi - lo) * max(0.f, chord - (lo * lo + lo * hi + hi * hi) / 3) / r2;
    }
    return sum;
  }
  float event(const Ray &ray, float a, float b, float depth) const {
    if (puffs.empty())
      return a + depth / density;
    float lo = a;
    for (int i = 0; i < 20; ++i) {
      float m = (lo + b) * .5f;
      if (optical(ray, a, m) < depth)
        lo = m;
      else
        b = m;
    }
    return (lo + b) * .5f;
  }
  float transmit(const Ray &ray, float t) const {
    float a, b;
    return span(ray, t, a, b) ? expf(-optical(ray, a, b)) : 1;
  }
  // Henyey-Greenstein. The cosine is between travel directions.
  float phase(float c) const {
    return (1 - sq(g)) / (4 * pi * powf(max(1e-4f, 1 + sq(g) - 2 * g * c), 1.5f));
  }
  V scatter(V d, float u, float v) const {
    const float c = abs(g) < 1e-3f
                        ? 1 - 2 * u
                        : (1 + sq(g) - sq((1 - sq(g)) / (1 - g + 2 * g * u))) / (2 * g);
    const float s = sqrtf(max(0.f, 1 - c * c)), phi = tau * v;
    const V x = perp(d), y = cross(d, x);
    return unit(x * (s * cosf(phi)) + y * (s * sinf(phi)) + d * c);
  }
};

// Triangles of materials that emit light, sampled by area times brightness.
struct Glowing {
  struct Panel {
    V a, ab, ac;
    V ta, tb, tc; // texture coordinates
    int ink;
    uint64_t mover; // bit of the mover it belongs to, 0 for the set
  };
  std::vector<Panel> panels;
  std::vector<double> cdf;
  double power = 0;
  std::vector<double> favour; // of each dimmer: how much more often it is sampled
  // The set and the movers have a table each, so a mover that comes, goes or
  // changes size leaves the light samples of the set as they were.
  void collect(const Scene &scene, bool movers) {
    for (size_t i = 0; i < scene.objects.size(); ++i) {
      const auto &o = scene.objects[i];
      const auto &skin = scene.skins[o.ink];
      const uint64_t mover = scene.moverBit(int(i));
      if (!skin.lit || (mover != 0) != movers)
        continue;
      const Placement place(o.pos, o.axes);
      for (const auto &f : o.shape->faces) {
        const auto &a = o.shape->points[f.a], &b = o.shape->points[f.b], &c = o.shape->points[f.c];
        const V p = place.point(a.p);
        const Panel panel{p,      place.point(b.p) - p, place.point(c.p) - p, a.attr,
                          b.attr, c.attr,               o.ink,                 mover};
        const double add = .5 * length(cross(panel.ab, panel.ac)) * photo::luma(skin.emission);
        if (!(add > 0))
          continue;
        power += add;
        panels.push_back(panel);
        cdf.push_back(power);
      }
    }
    share(scene);
  }
  // A dimmer may be turned up later, so one that is faint while it is traced
  // still gets its share of the samples. This changes the noise, not the light.
  void share(const Scene &scene) {
    if (scene.dimmers.empty() || panels.empty())
      return;
    std::vector<double> own(scene.dimmers.size());
    auto add = [&](size_t i) { return cdf[i] - (i ? cdf[i - 1] : 0); };
    for (size_t i = 0; i < panels.size(); ++i)
      if (const int part = scene.skins[panels[i].ink].part; part >= 0)
        own[part] += add(i);
    favour.assign(own.size(), 1);
    for (size_t k = 0; k < own.size(); ++k)
      if (own[k] > 0)
        favour[k] = std::max(1., power / (double(own.size() + 1) * own[k]));
    double last = 0, total = 0;
    for (size_t i = 0; i < panels.size(); ++i) {
      const double part = cdf[i] - last;
      last = cdf[i];
      const int k = scene.skins[panels[i].ink].part;
      cdf[i] = total += part * (k < 0 ? 1 : favour[k]);
    }
    power = total;
  }
  // Density over directions at distance t, for the light sample or its rival.
  float density(const Skin &skin, float t, float cosine) const {
    const double often = skin.part < 0 || favour.empty() ? 1 : favour[skin.part];
    return float(often * photo::luma(skin.emission) / power) * sq(t) / max(1e-6f, abs(cosine));
  }
};
} // namespace workbench
