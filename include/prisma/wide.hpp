#pragma once
#include "math.hpp"
#if defined(__AVX2__)
#include <immintrin.h>

// Eight-wide bounding volume hierarchy, collapsed from the binary tree in
// mesh.hpp. One node tests eight boxes and one pack tests eight triangles
// with the same operations, in the same order, as the scalar code: every
// distance and barycentric coordinate keeps its exact bits.
namespace prisma::wide {
struct alignas(32) Node {
  float lo[3][8], hi[3][8];
  int child[8]; // node index, or ~first pack
  uint32_t mask[8];
};
struct alignas(32) Pack {
  float a[3][8], ab[3][8], ac[3][8];
  uint32_t mask[8];
  int first = 0, more = 0; // packs that continue this leaf
};

struct Tree {
  std::vector<Node> nodes;
  std::vector<Pack> packs;
  // Closest hit: ties resolve to the lowest triangle index, so the result does
  // not depend on the traversal order or the width of the tree.
  template <bool any>
  void trace(const Ray &ray, const V &inv, uint32_t select, float &best, float &hu, float &hv,
             int &id) const {
    const __m256 ox = _mm256_set1_ps(ray.o.x), oy = _mm256_set1_ps(ray.o.y),
                 oz = _mm256_set1_ps(ray.o.z);
    const __m256 ix = _mm256_set1_ps(inv.x), iy = _mm256_set1_ps(inv.y),
                 iz = _mm256_set1_ps(inv.z);
    const __m256 dx = _mm256_set1_ps(ray.d.x), dy = _mm256_set1_ps(ray.d.y),
                 dz = _mm256_set1_ps(ray.d.z);
    const __m256i want = _mm256_set1_epi32(int(select));
    const __m256 zero = _mm256_setzero_ps(), one = _mm256_set1_ps(1);
    const bool nx = inv.x < 0, ny = inv.y < 0, nz = inv.z < 0;
    __m256 limit = _mm256_set1_ps(best);
    // The binary tree is at most 49 levels deep; each level leaves <= 7 siblings.
    int stack[352];
    float near[352];
    int top = 0, index = 0;
    for (;;) {
      if (index >= 0) {
        const Node &n = nodes[index];
        auto plane = [](const float *p, __m256 o, __m256 i) {
          return _mm256_mul_ps(_mm256_sub_ps(_mm256_load_ps(p), o), i);
        };
        const __m256 lo = _mm256_max_ps(
            _mm256_max_ps(plane(nx ? n.hi[0] : n.lo[0], ox, ix), plane(ny ? n.hi[1] : n.lo[1], oy, iy)),
            _mm256_max_ps(plane(nz ? n.hi[2] : n.lo[2], oz, iz), zero));
        const __m256 hi = _mm256_min_ps(
            _mm256_min_ps(plane(nx ? n.lo[0] : n.hi[0], ox, ix), plane(ny ? n.lo[1] : n.hi[1], oy, iy)),
            _mm256_min_ps(plane(nz ? n.lo[2] : n.hi[2], oz, iz), limit));
        const __m256i empty = _mm256_cmpeq_epi32(
            _mm256_and_si256(_mm256_load_si256(reinterpret_cast<const __m256i *>(n.mask)), want),
            _mm256_setzero_si256());
        unsigned hits = unsigned(_mm256_movemask_ps(
            _mm256_andnot_ps(_mm256_castsi256_ps(empty), _mm256_cmp_ps(lo, hi, _CMP_LE_OQ))));
        if (hits) {
          int j = __builtin_ctz(hits);
          hits &= hits - 1;
          if (!hits) {
            index = n.child[j];
            continue;
          }
          alignas(32) float d[8];
          _mm256_store_ps(d, lo);
          int node = n.child[j];
          float t = d[j];
          const int base = top;
          do {
            j = __builtin_ctz(hits);
            hits &= hits - 1;
            int other = n.child[j];
            float s = d[j];
            if (s < t) {
              std::swap(s, t);
              std::swap(other, node);
            }
            // Keep the stack sorted so the nearest sibling is popped first.
            int k = top++;
            if constexpr (!any)
              for (; k > base && near[k - 1] < s; --k) {
                near[k] = near[k - 1];
                stack[k] = stack[k - 1];
              }
            near[k] = s;
            stack[k] = other;
          } while (hits);
          index = node;
          continue;
        }
      } else {
        for (const Pack *p = &packs[~index];; ++p) {
          auto load = [](const float *x) { return _mm256_load_ps(x); };
          auto mul = [](__m256 a, __m256 b) { return _mm256_mul_ps(a, b); };
          auto sub = [](__m256 a, __m256 b) { return _mm256_sub_ps(a, b); };
          auto dot3 = [&](__m256 ax, __m256 ay, __m256 az, __m256 bx, __m256 by, __m256 bz) {
            return _mm256_add_ps(_mm256_add_ps(mul(ax, bx), mul(ay, by)), mul(az, bz));
          };
          const __m256 bx = load(p->ab[0]), by = load(p->ab[1]), bz = load(p->ab[2]);
          const __m256 cx = load(p->ac[0]), cy = load(p->ac[1]), cz = load(p->ac[2]);
          const __m256 px = sub(mul(dy, cz), mul(dz, cy)), py = sub(mul(dz, cx), mul(dx, cz)),
                       pz = sub(mul(dx, cy), mul(dy, cx));
          const __m256 det = dot3(bx, by, bz, px, py, pz);
          const __m256 f = _mm256_div_ps(one, det);
          const __m256 sx = sub(ox, load(p->a[0])), sy = sub(oy, load(p->a[1])),
                       sz = sub(oz, load(p->a[2]));
          const __m256 u = mul(dot3(sx, sy, sz, px, py, pz), f);
          const __m256 qx = sub(mul(sy, bz), mul(sz, by)), qy = sub(mul(sz, bx), mul(sx, bz)),
                       qz = sub(mul(sx, by), mul(sy, bx));
          const __m256 v = mul(dot3(dx, dy, dz, qx, qy, qz), f);
          const __m256 t = mul(dot3(cx, cy, cz, qx, qy, qz), f);
          const __m256 flat = _mm256_cmp_ps(_mm256_andnot_ps(_mm256_set1_ps(-0.f), det),
                                            _mm256_set1_ps(1.e-16f), _CMP_LT_OQ);
          __m256 ok = _mm256_and_ps(_mm256_cmp_ps(u, zero, _CMP_GE_OQ),
                                    _mm256_cmp_ps(v, zero, _CMP_GE_OQ));
          ok = _mm256_and_ps(ok, _mm256_cmp_ps(u, one, _CMP_LE_OQ));
          ok = _mm256_and_ps(ok, _mm256_cmp_ps(_mm256_add_ps(u, v), one, _CMP_LE_OQ));
          ok = _mm256_and_ps(ok, _mm256_cmp_ps(t, _mm256_set1_ps(eps), _CMP_GT_OQ));
          ok = _mm256_and_ps(ok, _mm256_cmp_ps(t, limit, any ? _CMP_LT_OQ : _CMP_LE_OQ));
          ok = _mm256_andnot_ps(flat, ok);
          const __m256i off = _mm256_cmpeq_epi32(
              _mm256_and_si256(_mm256_load_si256(reinterpret_cast<const __m256i *>(p->mask)), want),
              _mm256_setzero_si256());
          unsigned hits =
              unsigned(_mm256_movemask_ps(_mm256_andnot_ps(_mm256_castsi256_ps(off), ok)));
          if (hits) {
            alignas(32) float T[8], U[8], W[8];
            _mm256_store_ps(T, t);
            _mm256_store_ps(U, u);
            _mm256_store_ps(W, v);
            for (; hits; hits &= hits - 1) {
              int j = __builtin_ctz(hits), candidate = p->first + j;
              if (T[j] < best || (T[j] == best && candidate < id)) {
                best = T[j];
                hu = U[j];
                hv = W[j];
                id = candidate;
                if constexpr (any)
                  return;
              }
            }
            limit = _mm256_set1_ps(best);
          }
          if (!p->more)
            break;
        }
      }
      do {
        if (!top)
          return;
        --top;
      } while (near[top] > best);
      index = stack[top];
    }
  }
};
} // namespace prisma::wide
#endif
