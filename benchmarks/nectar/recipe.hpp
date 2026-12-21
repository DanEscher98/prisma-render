#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <vector>
#include <functional>
#include <cstdint>
#include <numbers>
namespace botanical {
using std::cos;
using std::exp;
using std::pow;
using std::sin;
using std::vector;
constexpr double TAU = 2 * std::numbers::pi;
struct D {
  double x, y, z;
  D operator+(D b) const { return {x + b.x, y + b.y, z + b.z}; }
  D operator-(D b) const { return {x - b.x, y - b.y, z - b.z}; }
  D operator*(double k) const { return {x * k, y * k, z * k}; }
  D rx(double a) const { return {x, y * cos(a) - z * sin(a), y * sin(a) + z * cos(a)}; }
  D rz(double a) const { return {x * cos(a) - y * sin(a), x * sin(a) + y * cos(a), z}; }
  double dot(D b) const { return x * b.x + y * b.y + z * b.z; }
  D cross(D b) const { return {y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x}; }
  D norm() const {
    double s = sqrt(dot(*this));
    return *this * (1. / (s ? s : 1.));
  }
};
inline D pose(D p) {
  auto [x, y, z] = p;
  D a = {x * .947 + .044 * y * y + .036 - .069 * y * y * (y < 0 ? 1 : 0), y, z};
  return (a * .978).rx(.148).rz(.105) - D{0, .021, 0};
}
inline double sp(double x, double p) { return std::copysign(pow(std::abs(x), p), x); }
struct Body {
  vector<D> p, n;
  vector<int> idx;
  template <class Sample> void surface(int seg, int rows, Sample pt) {
    const int base = p.size();
    for (int j = 0; j <= rows; ++j)
      for (int i = 0; i < seg; ++i) {
        double u = i * TAU / seg, t = double(j) / rows, h = .00012;
        const auto a = pt(u + h, t) - pt(u - h, t);
        const auto b = pt(u, std::min(1., t + h)) - pt(u, std::max(0., t - h));
        p.push_back(pt(u, t));
        n.push_back(a.cross(b).norm());
        int k = base + j * seg + i, l = base + j * seg + (i + 1) % seg;
        if (j < rows)
          idx.insert(idx.end(), {k, l, k + seg, k + seg, l, l + seg});
      }
    for (int i = 1; i < seg - 1; i++)
      idx.insert(idx.end(), {base, base + i + 1, base + i, base + rows * seg, base + rows * seg + i,
                             base + rows * seg + i + 1});
  }
  void separate(const vector<D> &centres) {
    for (int i = 0; i < int(centres.size()); i++) {
      constexpr int seg = 34;
      const int base = i * 680, end = base + 680;
      auto c = centres[i];
      const D floor = (pose({0, -.435, 0}) - c).norm();
      vector<std::pair<D, double>> planes;
      for (int k = 0; k < int(centres.size()); k++)
        if (k != i) {
          const D v = centres[k] - c;
          double b = v.dot(v) * .496;
          if (b < .26)
            planes.emplace_back(v, b);
        }
      for (int j = base; j < end; j++) {
        D r = p[j] - c;
        double inward =
            i < 86 ? 0 : std::clamp((floor.dot(r) / std::sqrt(r.dot(r)) - .24) / .65, 0., 1.);
        double scale = 1 + inward * inward * (3 - 2 * inward) * (i == 100 ? 1.26 : .783),
               width = .185 - .149 * inward;
        for (auto [v, b] : planes) {
          const double t = v.dot(r);
          if (t < b * .88 / scale)
            continue;
          const double bound = b / t, blend = std::max(0., width - std::abs(scale - bound));
          scale = std::min(scale, bound) - blend * blend / (4 * width);
        }
        if (scale != 1)
          p[j] = c + r * scale;
      }
      for (int j = base + seg; j < end - seg; j++) {
        int u = (j - base) % seg;
        D a = p[j + (u + 1 == seg ? 1 - seg : 1)] - p[j + (u == 0 ? seg - 1 : -1)];
        D b = p[j + seg] - p[j - seg];
        n[j] = a.cross(b).norm();
      }
    }
  }
};
struct Recipe {
  vector<D> centres;
  vector<std::function<void(Body &)>> fruit, styles;
  Recipe() {
    uint32_t state = 1924;
    auto rng = [&]() {
      state = state * 1664525u + 1013904223u;
      return state / 4294967296.;
    };
    struct Row {
      int count;
      double radius, y, w, h, d;
    };
    constexpr Row rings[] = {
        {18, .523, .683, .137, .183, .219},  {16, .578, .416, .164, .189, .216},
        {15, .546, .205, .172, .167, .214},  {14, .517, -.012, .174, .18, .195},
        {12, .443, -.229, .186, .176, .205}, {11, .381, -.43, .172, .161, .216},
        {8, .316, -.607, .169, .166, .177},  {6, .232, -.761, .178, .168, .185},
        {1, 0, -.812, .165, .129, .149}};
    for (int j = 0; j < 9; j++) {
      auto [count, ringRadius, level, width, height, depth] = rings[j];
      double phase = rng() * .4 + (j % 2) * .51 + (j % 3) * .204 + .29 + ((j + 1) % 4) * .061;
      for (int k = 0; k < count; k++) {
        double a = (k + phase + .34 * (rng() - .5)) * TAU / count, sa = sin(a), ca = cos(a);
        double radius = ringRadius + .063 * (rng() - .5) + .022 * sin(3 * a + .83 * j);
        double y = level +
                   (j == 0 ? .026 * sin(a - .61) + .014 * cos(a - .83) + .028 * sin(3 * a + .38) -
                                 .024 * cos(2 * a - .45) - .013
                           : 0) +
                   (j ? .071 : .036) * (rng() - .5) + .021 * sin(3 * a - .49 * j) +
                   (j < 2 ? .029 * sin(2 * a - .7) * (.57 - .48 * ca) : 0) -
                   .015 * (j == 0) * cos(a);
        double w = width * (.955 + .174 * rng());
        double h = height * (.93 + .17 * rng());
        double d = depth * (.93 + .16 * rng());
        double bank = (rng() - .5) * (j == 0 ? .51 : .905);
        double lean = .167 + .417 * (rng() - .5) - j * .062;
        double seed = rng() * TAU;
        const auto local = [=](D s) {
          auto [i, v, q] = s.rz(bank).rx(-lean);
          return pose({(radius + q) * sa + i * ca, y + v, (radius + q) * ca - i * sa});
        };
        centres.push_back(local({0, 0, .018}));
        double power = (j == 0 ? .772 : j < 3 ? .848 : .839) + .18 * rng();
        fruit.emplace_back([=](Body &o) {
          o.surface(34, 19, [=](double u, double t) {
            double f = (t - .5) * (std::numbers::pi - .044);
            if (t <= .002 || t >= .998) {
              double r = pow(cos(f), power);
              return local({w * r * cos(u) + .014 * sin(2 * f + seed), h * sp(sin(f), power),
                            -d * r * sin(u) + .01 * sin(2 * f + seed)});
            }
            double skin = 1 + .023 * sin(3 * u + seed + f) + .021 * cos(6 * u - 2 * f + seed) +
                          .009 * sin(9 * u + 2 * f);
            double q = pow(cos(f), power) * skin *
                       (1 + .016 * cos(u * 2 + seed + f * 4) +
                        .016 * sin(f * 3 + seed + u) * cos(f) * cos(f));
            double gx = cos(u) + .17 * sin(2 * f + seed), groove = exp(-45 * (gx * gx));
            return local(
                {w * q * sp(cos(u), power) + .014 * sin(2 * f + seed),
                 h * sp(sin(f), power) + .013 * cos(u + seed) * cos(f),
                 -d * q * sp(sin(u), power) * (1 - .015 * groove) + .01 * sin(2 * f + seed)});
          });
        });
        double side = (rng() - .5) * .172;
        double len = (.137 + .125 * rng()) *
                     (j == 0  ? .895
                      : j < 5 ? 1.15
                              : .817) *
                     (.794 + .292 * cos(3.22 * seed));
        double swing = (.043 + .028 * rng()) * (j < 5 ? 1 : .85);
        double hook = .052 * (rng() - .5);
        if (rng() < (j == 0 ? .69 : .984)) {
          styles.emplace_back([=](Body &o) {
            auto center = [=](double t) {
              return D{side * t * t + .017 * sin(seed + 3 * t) +
                           .022 * t * sin(1.77 * seed + 3 * t) + .0024 * sin(seed + 7 * t) * t,
                       -.045 - len * t + hook * sin(t * 4.1) + .021 * t * sin(seed + 4 * t) +
                           .003 * sin(7 * t + seed),
                       d * .841 + swing * (1 - exp(-10 * t)) + (j < 5 ? .061 : .038) * t +
                           .011 * sin(4 * t + seed)};
            };
            o.surface(7, 20, [=](double u, double t) {
              auto c = center(t), tangent = (center(t + .0001) - center(t - .0001)).norm();
              auto up = D{1, 0, 0}.cross(tangent).norm(), side2 = tangent.cross(up);
              double b = (.00322 + .00087 * sin(seed)) * (1 - .37 * t) +
                         .00278 * exp(-970 * ((t - .954) * (t - .954)));
              return local(c + (up * cos(u) + side2 * sin(u)) * b);
            });
          });
        }
      }
    }
  }
};
} // namespace botanical
