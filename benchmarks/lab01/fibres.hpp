#pragma once
#include "materials.hpp"

namespace lab {
// Optional native macro pass. Each filament is seeded from the original triangle,
// not its BVH position, and bends around the rotating object's local tangent.
struct Fibres {
  Mesh coat;
  int strands = 0;

  Fibres(const Mesh &body, float angle) {
    for (auto f : body.faces) {
      if (f.kind != Gel)
        continue;
      const auto &a = body.points[f.a], &b = body.points[f.b], &c = body.points[f.c];
      Stream rng{hash32(grid(f.a, f.b, f.c))};
      float area = .5f * length(cross(b.local - a.local, c.local - a.local));
      int count = int(area * 5280.f + rng.next());
      for (int i = 0; i < count; ++i) {
        float t = sqrtf(rng.next()), u = 1 - t, v = t * rng.next(), w = t - v;
        V p = a.p * u + b.p * v + c.p * w;
        V n = unit(a.n * u + b.n * v + c.n * w);
        V local = a.local * u + b.local * v + c.local * w;
        // The loader keeps the unturned normal in attr, so neither point
        // selection nor the tangent frame can jump as the camera rotates.
        V sourceNormal = unit(a.attr * u + b.attr * v + c.attr * w), r = perp(sourceNormal);
        float phi = tau * rng.next(), bend = rng.between(-.60f, .60f);
        float len = rng.between(.0048f, .017f), thick = rng.between(.00026f, .00075f);
        float rise = rng.between(.14f, .67f);
        V tangent = turn(r * cosf(phi) + cross(r, sourceNormal) * sinf(phi), angle);
        V across = unit(cross(n, tangent));
        // Reduce hidden hairs on the inner sides of the drupelets.
        if (dot(local, sourceNormal) < -.15f)
          continue;
        auto point = [&](float s) {
          return p + n * (len * rise * (1.56f * s - .56f * s * s) - .00014f) +
                 len * s * (tangent + across * (s * bend));
        };
        // Three triangular rings, plus end caps, with a taper towards the tip.
        int first = coat.points.size();
        for (int j = 0; j < 3; ++j) {
          float s = j * .5f;
          V root = point(s), axis = unit(point(s + .001f) - point(s - .001f));
          V v1 = unit(cross(axis, across)), v2 = cross(axis, v1);
          for (int k = 0; k < 3; ++k) {
            float theta = tau * k / 3;
            V dir = v1 * cosf(theta) + v2 * sinf(theta);
            coat.put({root + dir * (thick * (1 - .76f * s)), dir, axis, n});
          }
          if (j) {
            int firstInRing = first + 3 * j;
            for (int edge = 0; edge < 3; ++edge) {
              int q = firstInRing + edge, next = firstInRing + (edge + 1) % 3;
              coat.quad(q - 3, next - 3, next, q, Solid);
            }
          }
        }
        coat.face(first, first + 2, first + 1, Solid);
        coat.face(first + 6, first + 7, first + 8, Solid);
        ++strands;
      }
    }
    if (strands)
      coat.build();
  }
};

// A rigid transform preserves ray distances. For a turntable, keep the heavy
// fibre BVH in object space and transform the ray instead of rebuilding it.
struct VelvetStudio {
  MacroStudio base;
  const Fibres &geometry;
  float delta;
  VelvetStudio(const Mesh &body, const Fibres &layer, float offset)
      : base(body), geometry(layer), delta(offset) {}

  V trace(Ray ray, Hit hit, const Samples &s, V bg) const {
    V result = base.trace(ray, hit, s, bg);
    if (!geometry.strands)
      return result;
    Ray local = delta == 0 ? ray : Ray{turn(ray.o, -delta), turn(ray.d, -delta)};
    Hit h = geometry.coat.trace(local, visible, hit.t);
    if (h.id < 0)
      return result;
    Vertex fibre = geometry.coat.sample(h);
    if (delta != 0) {
      fibre.p = turn(fibre.p, delta);
      fibre.local = turn(fibre.local, delta);
      fibre.attr = turn(fibre.attr, delta);
    }
    V light = unit(V(-.74f, 1.38f, .42f) - fibre.p * .21f);
    V axis = unit(fibre.local);
    float lit = sat(.49f + .65f * dot(fibre.attr, light));
    float trans = .12f + .88f * ease(-.41f, .62f, fibre.p.y);
    if (base.mesh.trace<true>({fibre.p + light * .00024f, light}, visible, 1.85f).id >= 0)
      lit *= .16f;
    float glint = powf(sat(1 - sq(dot(unit(light - ray.d), axis))), 12);
    float scatter = lit * trans * (.28f + .83f * glint);
    return mix(result, result * .35f + V(1, .83, .73) * scatter, .76f);
  }
};
} // namespace lab
