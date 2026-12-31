#pragma once
#include "develop.hpp"
#include "oidn.hpp"
#include "reuse.hpp"
#include <optional>

namespace workbench {
// With PRISMA_CROP916 only the columns a 9:16 picture keeps are sampled, with a
// margin of 20 for the denoiser. The image stays square.
inline bool outsideCrop([[maybe_unused]] int x, [[maybe_unused]] int width) {
#ifdef PRISMA_CROP916
  return x < width * 7 / 32 - 20 || x > width * 25 / 32 + 20;
#else
  return false;
#endif
}
// One photographic frame. Samples accumulate over one or more poses (shutter
// slices), optionally stopping early where the pixel is already clean, and are
// then denoised once. A plain render is one slice of every sample.
class Film {
  int next = 0, width = 0, spp = 0, count = 0;
  std::array<float, 7> recipe{};
  bool raw = false;
  std::vector<V> sum;
  std::vector<float> moment; // sum of squared luminance
  std::vector<int> taken;
  std::vector<PhotoSet::Features> features;
  // Primary-ray coverage sum per pixel (see PhotoSet::trace). Empty unless
  // the recipe asked for alpha, so the default render pays nothing for it.
  std::vector<float> hits;
  // Movers each pixel's paths met, and during a pilot how many of its samples
  // met one of `watch`. Empty unless this frame keeps or reuses a film.
  std::vector<uint64_t> touch, front; // front: by its camera rays alone
  std::vector<V> head; // sums of the first few samples, kept to compare with
  std::vector<uint16_t> met;
  std::vector<unsigned char> shown; // in a pilot: a camera ray met one of `watch`
  std::vector<V> parts; // of `sum`, the share of each dimmer, pixel by pixel
  std::vector<float> hint;  // luminance of `parts` when `head` was taken
  std::vector<float> spreads; // `moment` of each share, and then of the rest
  uint64_t watch = 0;

  template <class Pick>
  void expose(int from, int to, int stride, int workers, const PhotoSet &set, const Lens &lens,
              const Vapor &vapor, Pick pick) {
    PRISMA_TIME(expose);
    prisma::detail::parallelRows(width, workers, [&](int y) {
      for (int x = 0; x < width; ++x) {
        if (outsideCrop(x, width))
          continue;
        const int i = y * width + x;
        if (!pick(i))
          continue;
        const uint32_t pixel = hash32(uint32_t(i));
        V total = sum[i];
        for (int j = from; j < to; j += stride) {
          const Samples s = set.samples({pixel, j}, x, y, spp);
          auto ray = lens.ray((x + s.at(0)) / width, (y + s.at(1)) / width, s);
          float covered;
          PhotoSet::Met movers;
          V shares[Scene::maxDimmers];
          V L = set.trace(ray, s, vapor, features.empty() ? nullptr : &features[i],
                           hits.empty() ? nullptr : &covered, touch.empty() ? nullptr : &movers,
                           parts.empty() ? nullptr : shares);
          if (!std::isfinite(L.x + L.y + L.z))
            throw std::runtime_error("non-finite radiance");
          if (!parts.empty()) {
            const V kept{L.x > 10 ? 10 / L.x : 1, L.y > 10 ? 10 / L.y : 1, L.z > 10 ? 10 / L.z : 1};
            const size_t lights = set.scene.dimmers.size();
            V rest = L * kept;
            for (size_t k = 0; k < lights; ++k) {
              const V share = shares[k] * kept;
              parts[i * lights + k] += share;
              spreads[i * (lights + 1) + k] += sq(photo::luma(share));
              rest = rest - share;
            }
            spreads[i * (lights + 1) + lights] += sq(photo::luma(rest));
          }
          L = vmin(L, 10);
          total += L;
          moment[i] += sq(photo::luma(L));
          ++taken[i];
          if (!hits.empty())
            hits[i] += covered;
          if (!touch.empty())
            touch[i] |= movers.any, front[i] |= movers.seen;
          if (movers.any & watch)
            ++met[i];
          if (movers.seen & watch)
            shown[i] = 1;
        }
        sum[i] = total;
      }
    });
  }
  float variance(int i) const {
    const int n = taken[i];
    return max(0.f, moment[i] / n - sq(photo::luma(sum[i] / float(n)))) / max(n - 1, 1);
  }
  // Double the samples only where the standard error, relative to the square
  // root of the exposed value, is still visible in a 3 x 3 neighbourhood.
  void adapt(int workers, const PhotoSet &set, const Lens &lens, const Vapor &vapor) {
    std::vector<unsigned char> active(sum.size(), 1);
    int done = 0;
    for (int until = min(16, spp);; until = min(2 * until, spp)) {
      expose(done, until, 1, workers, set, lens, vapor, [&](int i) { return active[i] != 0; });
      done = until;
      if (done == spp)
        return;
      std::vector<unsigned char> noisy(sum.size());
      prisma::detail::parallelRows(width, workers, [&](int y) {
        for (int x = 0; x < width; ++x) {
          if (outsideCrop(x, width))
            continue;
          float error = 0, light = 0;
          int n = 0;
          for (int v = max(0, y - 1); v <= min(width - 1, y + 1); ++v)
            for (int u = max(0, x - 1); u <= min(width - 1, x + 1); ++u, ++n) {
              const int j = v * width + u;
              error += variance(j);
              light += photo::luma(sum[j]) / taken[j];
            }
          error = sqrtf(error / n) * set.exposure;
          light = light / n * set.exposure;
          noisy[y * width + x] = error > set.noise * sqrtf(light + .001f);
        }
      });
      bool any = false;
      for (int y = 0; y < width; ++y)
        for (int x = 0; x < width; ++x) {
          if (outsideCrop(x, width))
            continue;
          bool keep = false;
          for (int v = max(0, y - 1); v <= min(width - 1, y + 1); ++v)
            for (int u = max(0, x - 1); u <= min(width - 1, x + 1); ++u)
              keep |= noisy[v * width + u] != 0;
          // A pixel that stopped stays stopped: its samples must stay a prefix.
          any |= active[y * width + x] = active[y * width + x] && keep;
        }
      if (!any)
        return;
    }
  }

  // The columns that are sampled: all, or those of the 9:16 crop.
  KeptFilm outline(const Reuse &reuse, const PhotoSet &set) const {
    KeptFilm film;
    film.key = reuse.key;
    film.world = KeptFilm::derived(set);
    film.width = width;
    film.spp = spp;
    while (film.from < width && outsideCrop(film.from, width))
      ++film.from;
    int end = width;
    while (end > film.from && outsideCrop(end - 1, width))
      --end;
    film.columns = end - film.from;
    film.guides = !features.empty();
    film.coverage = !hits.empty();
    film.movers = reuse.movers;
    film.lights = int(set.scene.dimmers.size());
    film.pilot = min(set.reusePilot, spp);
    film.tolerance = set.reuseTolerance;
    return film;
  }
  // Mark the pixels that a changed mover reached in the pilot, and those around
  // them where it did so often: the samples still to come would find more of the
  // same shadow or glow. Single finds far apart are bounced light. Growing each
  // of those would trace nearly every frame whole and gain nothing. Often is
  // one sample in fifty.
  void spread(const PhotoSet &set, const KeptFilm &area, int pilot,
              std::vector<unsigned char> &mark) const {
    const int grow = set.reuseGrow, columns = area.columns, side = columns + 1;
    std::vector<uint32_t> total(size_t(side) * (width + 1)); // finds above and to the left
    auto found = [&](int x, int y) { return met[size_t(y) * width + area.from + x]; };
    for (int y = 0; y < width; ++y)
      for (int x = 0; x < columns; ++x) {
        const size_t i = size_t(y + 1) * side + x + 1;
        total[i] = total[i - 1] + total[i - side] - total[i - side - 1] + found(x, y);
      }
    for (int y = 0; y < width; ++y)
      for (int x = 0; x < columns; ++x) {
        const int left = max(0, x - grow), right = min(columns, x + grow + 1);
        const int top = max(0, y - grow), bottom = min(width, y + grow + 1);
        const size_t a = size_t(top) * side, b = size_t(bottom) * side;
        const uint32_t finds = total[b + right] - total[b + left] - total[a + right] + total[a + left];
        const int samples = (right - left) * (bottom - top) * pilot;
        if (found(x, y) || (finds && 50 * finds >= uint32_t(samples)))
          mark[size_t(y) * width + area.from + x] = 1;
      }
  }
  // Four samples can miss a wire or the rim of a sleeve. Where one was seen
  // close by, look with the camera rays of all the samples still to come.
  void probe(int workers, const PhotoSet &set, const Lens &lens, const KeptFilm &area, int pilot,
             uint64_t fresh, std::vector<unsigned char> &mark) const {
    constexpr int reach = 8;
    std::vector<unsigned char> beside(shown.size()), near(shown.size());
    auto widen = [&](const auto &from, auto &to, int across, int down) {
      prisma::detail::parallelRows(width, workers, [&](int y) {
        for (int x = area.from; x < area.from + area.columns; ++x)
          for (int k = -reach; k <= reach && !to[size_t(y) * width + x]; ++k) {
            const int u = x + k * across, v = y + k * down;
            if (u >= 0 && u < width && v >= 0 && v < width)
              to[size_t(y) * width + x] = from[size_t(v) * width + u];
          }
      });
    };
    widen(shown, beside, 1, 0);
    widen(beside, near, 0, 1);
    prisma::detail::parallelRows(width, workers, [&](int y) {
      for (int x = area.from; x < area.from + area.columns; ++x) {
        const size_t i = size_t(y) * width + x;
        if (!near[i] || mark[i])
          continue;
        const uint32_t pixel = hash32(uint32_t(i));
        for (int j = shown[i] ? 0 : pilot; j < spp && !mark[i]; ++j) {
          const Samples s = set.samples({pixel, j}, x, y, spp);
          mark[i] = shown[i] ||
                    set.sees(lens.ray((x + s.at(0)) / width, (y + s.at(1)) / width, s), s, fresh);
        }
      }
    });
  }
  // The other rule, for a tolerance: the pilot has the seeds of the samples it
  // repeats, so `sum` and the base's head differ only by what changed. Mark the
  // pixels where they do, and those around which the change adds up. Every
  // dimmer is judged against its own light, so the rest of the picture may be
  // turned down later without showing what was let pass.
  void change(const PhotoSet &set, const KeptFilm &base, std::vector<unsigned char> &mark) const {
    const int lights = base.lights;
    const auto whole = [](V v) { return photo::luma({abs(v.x), abs(v.y), abs(v.z)}); };
    judge(set, base, mark, [&](size_t i, size_t k) {
      return std::pair{whole(sum[i] - base.head[k]), max(photo::luma(sum[i]), photo::luma(base.head[k]))};
    });
    for (int part = 0; part < lights; ++part)
      judge(set, base, mark, [&](size_t i, size_t k) {
        const float now = hint[i * lights + part], then = base.hint[k * lights + part];
        return std::pair{abs(now - then), max(now, then)};
      });
  }
  template <class Read>
  void judge(const PhotoSet &set, const KeptFilm &base, std::vector<unsigned char> &mark,
             Read read) const {
    const int grow = set.reuseGrow, columns = base.columns, side = columns + 1;
    std::vector<double> moved(size_t(side) * (width + 1)), light(moved.size());
    size_t k = 0;
    for (int y = 0; y < width; ++y)
      for (int x = 0; x < columns; ++x, ++k) {
        const auto [size, bright] = read(size_t(y) * width + base.from + x, k);
        const size_t i = size_t(y + 1) * side + x + 1;
        mark[size_t(y) * width + base.from + x] |= size > 0;
        moved[i] = moved[i - 1] + moved[i - side] - moved[i - side - 1] + size;
        light[i] = light[i - 1] + light[i - side] - light[i - side - 1] + bright;
      }
    for (int y = 0; y < width; ++y)
      for (int x = 0; x < columns; ++x) {
        const int left = max(0, x - grow), right = min(columns, x + grow + 1);
        const size_t a = size_t(max(0, y - grow)) * side,
                     b = size_t(min(width, y + grow + 1)) * side;
        auto around = [&](const std::vector<double> &t) {
          return t[b + right] - t[b + left] - t[a + right] + t[a + left];
        };
        if (around(moved) > set.reuseTolerance * around(light))
          mark[size_t(y) * width + base.from + x] = 1;
      }
  }
  // Count what was traced, for the report. The crop leaves some columns out.
  void account(Reuse &reuse, std::vector<unsigned char> mark) const {
    for (int y = 0; y < width; ++y)
      for (int x = 0; x < width; ++x) {
        auto &m = mark[size_t(y) * width + x];
        if (outsideCrop(x, width))
          m = 0;
        else
          ++(m ? reuse.traced : reuse.reused);
      }
    reuse.mask = std::move(mark);
  }
  // Trace the frame, or only what differs from the kept film of the same set.
  // A pilot, the first samples of the new scene, finds where. Within a
  // tolerance that is where its light has changed. With none, it is every pixel
  // whose old paths met a mover that changed or whose pilot meets one. A traced
  // pixel gets the samples of a full render, in the same order, so it is that
  // pixel.
  void renew(Reuse &reuse, int workers, const PhotoSet &set, const Lens &lens,
             const Vapor &vapor) {
    KeptFilm area = outline(reuse, set), base;
    const auto everywhere = [](int) { return true; };
    touch.assign(sum.size(), 0);
    front.assign(sum.size(), 0);
    if (!reuse.base.empty())
      try {
        base.read(reuse.base, area);
        reuse.accepted = true;
      } catch (const std::exception &error) {
        reuse.note = error.what();
      }
    std::vector<unsigned char> mark(sum.size(), !reuse.accepted);
    if (!reuse.accepted) {
      expose(0, area.pilot, 1, workers, set, lens, vapor, everywhere);
      begin();
      expose(area.pilot, spp, 1, workers, set, lens, vapor, everywhere);
      area.tolerance = 0;
    } else {
      const bool loose = set.reuseTolerance > 0;
      area.pilot = base.pilot;
      area.tolerance = base.tolerance;
      std::map<std::string, const Mover *> before, now;
      for (const auto &m : base.movers)
        before[m.name] = &m;
      for (const auto &m : reuse.movers)
        now[m.name] = &m;
      uint64_t old = 0, fresh = 0;
      for (const auto &m : reuse.movers)
        if (auto it = before.find(m.name); it == before.end() || it->second->hash != m.hash) {
          fresh |= m.bit();
          reuse.changed.push_back(m.name);
        }
      // Bits are numbered per scene: translate those of movers that stayed.
      uint64_t renamed[64] = {};
      for (const auto &m : base.movers) {
        auto it = now.find(m.name);
        if (it == now.end() || it->second->hash != m.hash) {
          old |= m.bit();
          if (it == now.end())
            reuse.changed.push_back(m.name);
        } else
          renamed[m.id - 1] |= it->second->bit();
      }
      // Only a mover that went leaves nothing to look for: its bits say it all.
      if (fresh || (old && loose)) {
        reuse.pilot = base.pilot;
        met.assign(sum.size(), 0);
        shown.assign(sum.size(), 0);
        watch = fresh;
        expose(0, reuse.pilot, 1, workers, set, lens, vapor, everywhere);
        watch = 0;
        begin();
        if (loose) {
          change(set, base, mark);
          area.tolerance = max(base.tolerance, set.reuseTolerance);
        } else
          spread(set, area, reuse.pilot, mark);
        if (fresh)
          probe(workers, set, lens, area, reuse.pilot, fresh, mark);
      } else {
        head.resize(sum.size());
        hint.resize(parts.size());
      }
      size_t k = 0;
      for (int y = 0; y < width; ++y)
        for (int x = area.from; x < area.from + area.columns; ++x, ++k) {
          const size_t i = size_t(y) * width + x;
          mark[i] |= ((loose ? base.front[k] : base.touch[k]) & old) != 0;
          if (mark[i])
            continue;
          sum[i] = base.sum[k];
          head[i] = base.head[k];
          std::copy_n(base.parts.begin() + k * base.lights, base.lights,
                      parts.begin() + i * base.lights);
          if (base.lights)
            std::copy_n(base.spreads.begin() + k * (base.lights + 1), base.lights + 1,
                        spreads.begin() + i * (base.lights + 1));
          std::copy_n(base.hint.begin() + k * base.lights, base.lights,
                      hint.begin() + i * base.lights);
          moment[i] = base.moment[k];
          taken[i] = spp;
          if (!features.empty())
            features[i] = base.features[k];
          if (!hits.empty())
            hits[i] = base.hits[k];
          touch[i] = front[i] = 0;
          for (uint64_t bits = base.touch[k]; bits; bits &= bits - 1)
            touch[i] |= renamed[std::countr_zero(bits)];
          for (uint64_t bits = base.front[k]; bits; bits &= bits - 1)
            front[i] |= renamed[std::countr_zero(bits)];
        }
      const auto marked = [&](int i) { return mark[i] != 0; };
      if (!reuse.pilot) {
        expose(0, base.pilot, 1, workers, set, lens, vapor, marked);
        for (size_t i = 0; i < head.size(); ++i)
          if (mark[i])
            begin(i);
      }
      expose(base.pilot, spp, 1, workers, set, lens, vapor, marked);
    }
    account(reuse, std::move(mark));
    if (!reuse.save.empty() && !(reuse.accepted && reuse.changed.empty() &&
                                 reuse.save == reuse.base))
      keep(reuse, std::move(area));
  }
  // Keep what the first samples gave, of one pixel or of all.
  void begin(size_t i) {
    head[i] = sum[i];
    const size_t lights = parts.size() / sum.size();
    for (size_t k = i * lights; k < (i + 1) * lights; ++k)
      hint[k] = photo::luma(parts[k]);
  }
  void begin() {
    head.resize(sum.size());
    hint.resize(parts.size());
    for (size_t i = 0; i < sum.size(); ++i)
      begin(i);
  }
  void keep(Reuse &reuse, KeptFilm film) const {
    auto pick = [&](const auto &from, auto &to, size_t each = 1) {
      if (from.empty())
        return;
      to.reserve(film.pixels() * each);
      for (int y = 0; y < width; ++y) {
        const auto row = from.begin() + (size_t(y) * width + film.from) * each;
        to.insert(to.end(), row, row + film.columns * each);
      }
    };
    pick(sum, film.sum);
    pick(head, film.head);
    pick(moment, film.moment);
    pick(touch, film.touch);
    pick(front, film.front);
    pick(features, film.features);
    pick(hits, film.hits);
    pick(parts, film.parts, film.lights);
    pick(spreads, film.spreads, film.lights + 1);
    pick(hint, film.hint, film.lights);
    // A film only saves time later. Failing to keep it must not lose the frame.
    try {
      film.write(reuse.save);
      reuse.saved = true;
    } catch (const std::exception &error) {
      reuse.note = error.what();
    }
  }

  // Give every dimmer its strength. The spread of the samples, which only the
  // denoiser reads, is put together from that of each light on its own.
  void relight(const std::vector<Dimmer> &dimmers) {
    const size_t lights = dimmers.size();
    if (std::all_of(dimmers.begin(), dimmers.end(), [](auto &d) { return equal(d.gain, V(1)); }))
      return;
    for (size_t i = 0; i < sum.size(); ++i) {
      const float n = float(taken[i]);
      if (!(n > 0))
        continue;
      V now = sum[i], rest = sum[i];
      float spread = 0;
      auto add = [&](size_t k, V part, float grown) {
        spread += sq(grown) * max(0.f, spreads[i * (lights + 1) + k] / n - sq(photo::luma(part) / n));
      };
      for (size_t k = 0; k < lights; ++k) {
        const V part = parts[i * lights + k], gain = dimmers[k].gain;
        const float before = photo::luma(part);
        now += part * (gain - V(1));
        rest = rest - part;
        add(k, part, before > 0 ? photo::luma(part * gain) / before : 0);
      }
      add(lights, rest, 1);
      sum[i] = vmax(now, 0);
      moment[i] = n * (spread + sq(photo::luma(sum[i]) / n));
    }
  }

public:
  // The caller discards this object on any worker error or after delivery.
  // Return no frame until all slices have contributed.
  std::optional<Frame> add(int index, int slices, int w, int samples, int workers, bool linear,
                           const PhotoSet &set, const Lens &lens, const Lens &guide,
                           const Vapor &vapor, Reuse *reuse = nullptr) {
    if (slices < 1 || samples < 1 || samples > 256 || samples % slices || w < 1 ||
        index >= slices || index != next)
      throw std::invalid_argument("invalid shutter slice order or dimensions");
    if (set.noise > 0 && slices > 1)
      throw std::invalid_argument("noise needs a single shutter slice");
    const std::array<float, 7> asked{set.exposure,      float(set.denoise), float(set.neural),
                                     float(set.detail), float(set.blue),    float(set.seed),
                                     float(set.alpha)};
    if (next == 0) {
      width = w;
      spp = samples;
      count = slices;
      recipe = asked;
      raw = linear;
      sum.resize(size_t(w) * w);
      moment.resize(sum.size());
      taken.resize(sum.size());
      if (!raw && (set.neural || (set.denoise && set.detail)))
        features.resize(sum.size());
      if (set.alpha)
        hits.assign(sum.size(), 0.f);
      if (vapor.density > 0 && !set.scene.dimmers.empty())
        throw std::invalid_argument("dimmers do not work in vapor");
      if (const size_t lights = set.scene.dimmers.size()) {
        parts.resize(sum.size() * lights);
        spreads.resize(sum.size() * (lights + 1));
      }
      if (!raw && set.neural)
        Oidn::shared(); // fail before the render, not after it
    } else if (width != w || spp != samples || count != slices || raw != linear || recipe != asked)
      throw std::invalid_argument("mismatched shutter slice settings");
    const char *whole = set.noise > 0          ? "noise stops pixels at different counts"
                        : count > 1            ? "shutter slices"
                        : vapor.density > 0    ? "vapor"
                                               : nullptr;
    if (reuse && whole) {
      reuse->note = std::string("films are not kept with this option: ") + whole;
      account(*reuse, std::vector<unsigned char>(sum.size(), 1));
    }
    if (set.noise > 0)
      adapt(workers, set, lens, vapor);
    else if (reuse && !whole)
      renew(*reuse, workers, set, lens, vapor);
    else
      expose(index, spp, count, workers, set, lens, vapor, [](int) { return true; });
    if (++next != count)
      return std::nullopt;
    relight(set.scene.dimmers);
    return resolve(workers, set, guide);
  }
  // Straight alpha (0..1), one value per pixel, resolved from the primary-ray
  // coverage summed in `expose`. Empty when the recipe didn't ask for it, or
  // when the frame was adopted rather than exposed here (see `adopt`).
  std::vector<float> alpha() const {
    if (hits.empty())
      return {};
    std::vector<float> out(hits.size());
    for (size_t i = 0; i < out.size(); ++i)
      out[i] = taken[i] ? hits[i] / float(taken[i]) : 0.f;
    return out;
  }
  // Resolve sums made elsewhere: RGB plus squared luminance per pixel.
  Frame adopt(const std::vector<std::array<float, 4>> &sums, int w, int samples, bool linear,
              int workers, const PhotoSet &set, const Lens &guide) {
    width = w;
    spp = samples;
    raw = linear;
    for (const auto &p : sums) {
      if (!std::isfinite(p[0] + p[1] + p[2] + p[3]))
        throw std::runtime_error("non-finite Photoreal output");
      sum.push_back({p[0], p[1], p[2]});
      moment.push_back(p[3]);
      taken.push_back(samples);
    }
    return resolve(workers, set, guide);
  }

private:
  Frame resolve(int workers, const PhotoSet &set, const Lens &guide) {
    PRISMA_TIME(resolve);
    Frame frame{std::move(sum)};
    std::vector<float> spread(set.denoise && !raw && !set.neural ? taken.size() : 0);
    std::vector<V> albedo, normal;
    for (size_t i = 0; i < taken.size(); ++i) {
      const float n = float(taken[i]);
      frame.samples += taken[i];
      frame.linear[i] = frame.linear[i] / n;
      if (!spread.empty())
        spread[i] = max(0.f, moment[i] / taken[i] - sq(photo::luma(frame.linear[i]))) /
                    max(taken[i] - 1, 1);
      if (!features.empty()) {
        albedo.push_back(vmin(features[i].albedo / n, 1));
        normal.push_back(features[i].normal / n);
      }
    }
    if (raw)
      return frame;
    if (set.neural)
      Oidn::shared().filter(frame.linear, albedo, normal, width, workers);
    else if (set.denoise && spp > 1)
      Develop(width).filter(frame.linear, spread, albedo, workers, set, guide);
    return frame;
  }
};
} // namespace workbench
