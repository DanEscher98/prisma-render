#pragma once
#include "light.hpp"
#include "look.hpp"
#include "textures.hpp"

namespace workbench {
struct PhotoSet {
  const Scene &scene;
  const Mesh *mesh;
  Mesh relief;
  photo::Panorama env;
  float gain, radius, rough, focal, stop, focus, exposure;
  V floor, front;
  float start, curve;
  bool marble, denoise, energy, physical;
  float metalEdge, glassRough, dispersion;
  int bounces;
  bool blue = false, neural = false, detail = false;
  float noise = 0; // stop sampling a pixel below this visible error; 0 = never
  Look look;
  uint32_t seed = 0;
  // What the camera sees first, averaged over the pixel: denoiser guides.
  struct Features {
    V albedo, normal;
  };
  Maps maps;
  std::vector<Texture> textures;
  std::vector<Softbox> boxes;

  PhotoSet(const PhotoSet &) = delete;
  PhotoSet &operator=(const PhotoSet &) = delete;
  PhotoSet(const Scene &s, Reader &r) : scene(s), mesh(&s.mesh) {
    auto path = assetPath(r);
    float rotation = rad(r.number());
    gain = r.number();
    if (!path.empty()) {
      std::ifstream in(path, std::ios::binary);
      env = photo::Panorama(in, rotation);
    }
    floor = r.vec();
    radius = .01f * r.number();
    rough = r.number();
    front = turn({0, 0, 1}, rad(r.number()));
    start = r.number() * .01f;
    curve = r.number() * .01f;
    marble = r.count(1);
    denoise = r.count(1);
    focal = r.number();
    stop = r.number();
    focus = r.number();
    exposure = exp2f(r.number());
    bounces = r.count(32);
    int count = r.count(16);
    for (int i = 0; i < count; ++i) {
      V p = r.vec() * .01f, target = r.vec() * .01f;
      float w = r.number() * .01f, h = r.number() * .01f;
      boxes.emplace_back(p, target, r.vec(), w, h, 1, 1, 0);
    }
    if (!env.mean && boxes.empty())
      boxes.emplace_back(V(-4, 6, 3), V(0, 1, 0), V(6, 5.7f, 5.4f), 5, 5, 1, 1, 0);
    for (size_t i = 0; i < scene.palette.size(); i++)
      textures.emplace_back(r, maps);
    r.readOptions();
    // Engine extensions. Defaults keep the reference renderer bit for bit.
    blue = r.option("sampler", 0, 0, 1) > 0;
    seed = uint32_t(r.option("seed", 0, 0, 65535));
    neural = r.option("oidn", 0, 0, 1) > 0;
    detail = r.option("detail", 0, 0, 1) > 0;
    noise = r.option("noise", 0, 0, 1);
    look = {int(r.option("tonemap", 0, 0, 3)), exposure, r.option("glare", 0, 0, .5f)};
    float flag = r.option("energy", 0, 0, 1);
    if (flag != 0 && flag != 1)
      throw std::invalid_argument("energy must be 0 or 1");
    energy = flag == 1;
    metalEdge = r.option("metal_edge", 0, 0, 1);
    glassRough = r.option("glass_rough", 0, 0, 1);
    dispersion = r.option("dispersion", 0, 0, 1);
    physical = energy || metalEdge > 0 || glassRough > 0 || dispersion > 0;
    r.endOptions();
    if (std::any_of(textures.begin(), textures.end(), [](auto &t) { return t.height; }))
      displace();
  }
  // Displace a private copy along a fixed local axis. Split normals at a
  // shared position must give the same offset, including at primitive seams.
  void displace() {
    relief.points = scene.mesh.points;
    relief.faces = scene.mesh.faces;
    for (auto &v : relief.points) {
      const auto &o = scene.objects[int(v.attr.x)];
      const auto &map = textures[o.ink];
      if (!map.height)
        continue;
      v.p += o.axes(map.offset(v.local)) * .01f;
      v.n = {};
    }
    for (auto f : relief.faces) {
      auto &a = relief.points[f.a], &b = relief.points[f.b], &c = relief.points[f.c];
      if (!textures[scene.objects[int(a.attr.x)].ink].height)
        continue;
      V g = cross(b.p - a.p, c.p - a.p);
      if (dot(g, g) < 1.e-22f)
        throw std::invalid_argument("displacement collapsed a face");
      a.n += g;
      b.n += g;
      c.n += g;
    }
    for (auto &v : relief.points)
      if (textures[scene.objects[int(v.attr.x)].ink].height)
        v.n = unit(v.n);
    relief.build();
    mesh = &relief;
  }
  Lens camera(V eye, V target, float fov) const {
    float mm = focal ? focal : 18 / tanf(rad(fov) * .5f);
    if (focal)
      fov = 2 * atanf(18 / focal) * 180 / pi;
    if (focus)
      target = eye + unit(target - eye) * (.01f * focus);
    return Lens(eye, target, fov, stop ? .005f * mm / stop : 0);
  }
  Samples samples(Samples s, int x, int y, int spp) const {
    if (blue)
      return s.ordered(x, y, spp, seed);
    if (seed)
      s.pixel = hash32(s.pixel + 0x9e3779b9u * seed);
    return s;
  }
  // A floor disc, optionally continued into a seamless paper sweep. The
  // same intersections participate in lighting, visibility and reflections.
  float plane(Ray ray, V *normal = nullptr) const {
    float t = 1e15f;
    if (!radius)
      return t;
    float x = -dot(ray.o, front) - start, dx = -dot(ray.d, front);
    auto accept = [&](float d, V n) {
      if (d <= eps || d >= t)
        return;
      V p = ray.at(d);
      if (curve ? abs(dot(p, cross(front, {0, 1, 0}))) > radius || dot(p, front) > radius
                : sq(p.x) + sq(p.z) > sq(radius))
        return;
      if (normal)
        *normal = n;
      t = d;
    };
    if (ray.o.y > 0 && ray.d.y < -1e-6f) {
      float d = -ray.o.y / ray.d.y;
      if (!curve || x + d * dx <= 0)
        accept(d, {0, 1, 0});
    }
    if (!curve)
      return t;
    if (dx > 1.e-6f) {
      float d = (curve - x) / dx;
      if (ray.at(d).y >= curve)
        accept(d, front);
    }
    float y = ray.o.y - curve, dy = ray.d.y, a = sq(dx) + sq(dy), b = x * dx + y * dy;
    float disc = sq(b) - a * (sq(x) + sq(y) - sq(curve));
    if (a > 1e-10f && disc >= 0) {
      float d = (sqrtf(disc) - b) / a;
      float u = x + dx * d, v = y + dy * d;
      if (u >= 0 && v <= 0)
        accept(d, unit(front * u - V(0, v, 0)));
    }
    return t;
  }
  V sky(V d, float &pdf) const {
    pdf = 0;
    if (!env.mean)
      return V(.16f * gain);
    return env.lookup(d, pdf) * gain;
  }
  // Finite one-sided luminous panels. Return their directional density at
  // the previous vertex for the complementary BSDF-sampled MIS term.
  int emitter(Ray ray, float &t, float &pdf) const {
    int id = -1;
    for (int i = 0; i < int(boxes.size()); ++i) {
      const auto &b = boxes[i];
      float c = -dot(ray.d, b.normal);
      if (c < 1e-6f)
        continue;
      float dist = dot(ray.o - b.p, b.normal) / c;
      if (dist < eps || dist >= t)
        continue;
      V p = ray.at(dist) - b.p;
      if (abs(dot(p, b.axis)) > b.width * .5f || abs(dot(p, b.up)) > b.height * .5f)
        continue;
      id = i;
      t = dist;
      pdf = sq(dist) / (c * b.width * b.height * boxes.size());
    }
    return id;
  }
  template <bool Physical>
  V direct(V o, V g, const photo::BSDF &bsdf, const photo::PathSamples &s) const {
    V sum;
    auto sample = [&](V d, float t, const V *panel, float pdf) {
      if (dot(d, g) <= 0 || pdf <= 0)
        return;
      // Reject occlusion before paying for the full scattering evaluation.
      if (dot(d, bsdf.n) <= 0 || bsdf.wo.z <= 0)
        return;
      Ray shadow{o, d};
      if (plane(shadow) < t || mesh->trace<true>(shadow, visible, t).id >= 0)
        return;
      float near = t - eps, dummy = 0;
      if (emitter(shadow, near, dummy) >= 0)
        return;
      auto f = bsdf.template eval<Physical>(d);
      if (f.pdf <= 0)
        return;
      // Only project an environment direction into the panorama if visible.
      V light = panel ? *panel : sky(d, dummy);
      sum += light * f.value * (photo::powerWeight(pdf, f.pdf) / pdf);
    };
    if (!boxes.empty()) {
      auto &b = boxes[min(int(s.at(4) * boxes.size()), int(boxes.size()) - 1)];
      V delta = b.sample(s.at(5), s.at(6)) - o;
      float t = length(delta);
      V d = unit(delta);
      float c = -dot(b.normal, d);
      if (c > 1e-6f)
        sample(d, t, &b.rgb, sq(t) / (b.width * b.height * c * boxes.size()));
    }
    if (env.mean && gain > 0) {
      float pdf = 0;
      V d = s.source.blue ? env.sample(s.at(7), s.at(9), pdf)
                          : env.sample(s.at(7), s.at(8), s.at(9), pdf);
      sample(d, 1e14f, nullptr, pdf);
    }
    return sum;
  }
  V trace(Ray ray, const Samples &sample, const Vapor &vapor, Features *seen = nullptr) const {
    // Branch once per camera ray; the legacy instantiation has no per-hit
    // material option tests or extra path dimensions.
    return physical ? tracePath<true>(ray, sample, vapor, seen)
                    : tracePath<false>(ray, sample, vapor, seen);
  }
  template <bool Physical>
  V tracePath(Ray ray, const Samples &sample, const Vapor &vapor, Features *seen) const {
    Ray primary = ray;
    V result, weight(1);
    float prev = 0, first = 1e15f;
    Medium medium;
    int channel = -1;
    for (int depth = 0; depth <= bounces; ++depth) {
      photo::PathSamples s{sample, depth};
      V groundNormal;
      float ground = plane(ray, &groundNormal), pdf = 0;
      auto h = mesh->trace(ray, visible, ground);
      float t = min(h.t, ground);
      int light = emitter(ray, t, pdf);
      if (depth == 0)
        first = t;
      if (light >= 0 || t >= 1e14f) {
        V L = light >= 0 ? boxes[light].rgb : sky(ray.d, pdf);
        if (seen)
          seen->albedo += vmin(weight * L, 1);
        result += weight * L * (prev > 0 ? photo::powerWeight(prev, pdf) : 1);
        break;
      }
      if (depth == bounces)
        break;
      weight = weight * medium.transmit(t);
      V p = ray.at(t), g{0, 1, 0}, n = g, axis{1, 0, 0};
      Ink m;
      if (h.id < 0) {
        n = g = groundNormal;
        m = floorInk(p, floor, rough, marble, n);
      } else {
        auto v = mesh->sample(h);
        const auto &obj = scene.objects[int(v.attr.x + .5f)];
        m = scene.palette[obj.ink];
        g = mesh->geometricNormal(h);
        bool front = dot(g, ray.d) < 0;
        if (!front)
          g = -g;
        n = dot(v.n, g) >= 0 ? v.n : -v.n;
        if (m.ior > 1) {
          if (dot(n, ray.d) >= 0)
            n = g;
          Medium next = front ? Medium{m.ior, (V(1) - m.color) * 2.f} : Medium{};
          if constexpr (Physical) {
            if (glassRough > 0 || dispersion > 0) {
              // Glass never uses next-event estimation. Only refracted paths
              // change the medium, and once assigned the RGB band persists.
              auto event = photo::sampleGlass(ray.d, n, g, medium.ior, next.ior, glassRough,
                                              dispersion, channel, glassRough > 0 ? s.at(4) : 0,
                                              glassRough > 0 ? s.at(5) : 0, s.at(12),
                                              dispersion > 0 && channel < 0 ? s.at(6) : 0);
              if (!(event.weight.x || event.weight.y || event.weight.z))
                break;
              weight = weight * event.weight;
              if (event.transmitted) {
                medium = {event.nextIor, next.absorption};
                channel = event.channel;
              }
              ray = {p + g * (event.transmitted ? -2 * eps : 2 * eps), event.direction};
              prev = 0; // The glass estimator has no competing light sample.
              continue;
            }
          }
          auto split = dielectric(ray.d, n, medium.ior, next.ior);
          // A smooth shading normal can bend the ray to the wrong side of
          // the actual interface. In that case use the geometric normal.
          if (dot(split.transmitted, g) > 0)
            split = dielectric(ray.d, g, medium.ior, next.ior);
          if (s.at(12) < split.reflection) {
            V d = reflect(ray.d, n);
            ray = {p + g * (2 * eps), dot(d, g) > 0 ? d : reflect(ray.d, g)};
          } else {
            ray = {p - g * (2 * eps), split.transmitted};
            medium = next;
          }
          prev = 0;
          continue;
        }
        textures[obj.ink].apply(m, n, v.local, obj.axes);
        axis = obj.axes.x;
      }
      if (dot(n, ray.d) > -.0001f || dot(n, g) < .15f)
        n = g;
      photo::BSDF bsdf(n, axis, -ray.d, m.color, m.metal, m.rough, m.anisotropy, m.coat);
      if constexpr (Physical)
        bsdf.physical(m.color, m.metal, energy, metalEdge);
      if (seen) {
        seen->albedo += weight * m.color;
        seen->normal += n;
        seen = nullptr;
      }
      V origin = p + g * (2 * eps);
      result += weight * direct<Physical>(origin, g, bsdf, s);
      V d = bsdf.sample(s.at(10), s.at(11), s.at(12));
      if (dot(g, d) <= 0)
        break;
      auto f = bsdf.eval<Physical>(d);
      if (f.pdf <= 1e-12f)
        break;
      prev = f.pdf;
      weight = weight * (f.value / prev);
      ray = {origin, unit(d)};
      if (depth >= 3) {
        float survive = std::clamp(max(weight.x, max(weight.y, weight.z)), .1f, .95f);
        if (s.at(13) >= survive)
          break;
        weight = weight / survive;
      }
    }
    return vapor.apply(primary, first, result);
  }
};
} // namespace workbench
