#pragma once
// Counters and phase timers for the CPU renderer. Nothing here exists unless the
// build defines PRISMA_PROFILE, so a normal build is unchanged.
//
// Each thread counts on its own and adds its totals when it ends. At exit one
// line of JSON goes to $PRISMA_PROFILE_OUT, or to stderr.
#ifdef PRISMA_PROFILE
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#if defined(__x86_64__)
#include <x86intrin.h>
#endif

namespace prisma::profile {
#define PRISMA_COUNTERS(X)                                                                         \
  X(paths) X(vertices) X(closest_rays) X(shadow_rays) X(closest_fallbacks) X(shadow_fallbacks)     \
  X(wide_nodes) X(wide_packs) X(binary_nodes) X(binary_triangles) X(texture_samples)         \
  X(doubt_rival) X(doubt_rim)
#define PRISMA_TIMERS(X)                                                                           \
  X(expose) X(closest_wide) X(shadow_wide) X(closest_binary) X(shadow_binary) X(direct)            \
  X(surface) X(resolve)

enum Count {
#define X(name) n_##name,
  PRISMA_COUNTERS(X)
#undef X
      count_kinds
};
enum Timer {
#define X(name) t_##name,
  PRISMA_TIMERS(X)
#undef X
      timer_kinds
};

inline uint64_t tick() {
#if defined(__x86_64__)
  return __rdtsc();
#else
  return uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
#endif
}

struct Totals {
  uint64_t count[count_kinds] = {}, ticks[timer_kinds] = {};
  std::map<int, uint64_t> doubted; // by part: whose surface the doubtful hit was on
  uint64_t born = tick();
  std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
  std::mutex lock;
  ~Totals() {
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const double rate = seconds > 0 ? double(tick() - born) / seconds : 1;
    const char *path = std::getenv("PRISMA_PROFILE_OUT");
    FILE *out = path && *path ? std::fopen(path, "a") : stderr;
    if (!out)
      out = stderr;
    std::fprintf(out, "{\"seconds\":%.3f", seconds);
#define X(name) std::fprintf(out, ",\"" #name "\":%llu", (unsigned long long)count[n_##name]);
    PRISMA_COUNTERS(X)
#undef X
#define X(name) std::fprintf(out, ",\"" #name "_s\":%.4f", double(ticks[t_##name]) / rate);
    PRISMA_TIMERS(X)
#undef X
    std::fprintf(out, ",\"doubted\":{");
    const char *comma = "";
    for (auto [part, n] : doubted)
      std::fprintf(out, "%s\"%d\":%llu", comma, part, (unsigned long long)n), comma = ",";
    std::fprintf(out, "}}\n");
    if (out != stderr)
      std::fclose(out);
  }
};
inline Totals totals;

struct Local {
  uint64_t count[count_kinds] = {}, ticks[timer_kinds] = {};
  std::map<int, uint64_t> doubted;
  ~Local() {
    std::lock_guard guard(totals.lock);
    for (int i = 0; i < count_kinds; ++i)
      totals.count[i] += count[i];
    for (int i = 0; i < timer_kinds; ++i)
      totals.ticks[i] += ticks[i];
    for (auto [part, n] : doubted)
      totals.doubted[part] += n;
  }
};
inline thread_local Local local;

struct Scope {
  Timer what;
  uint64_t from = tick();
  explicit Scope(Timer what) : what(what) {}
  ~Scope() { local.ticks[what] += tick() - from; }
};
} // namespace prisma::profile
#define PRISMA_COUNT(name) (++prisma::profile::local.count[prisma::profile::n_##name])
#define PRISMA_TIME(name) const prisma::profile::Scope prisma_scope_##name(prisma::profile::t_##name)
#else
#define PRISMA_COUNT(name) ((void)0)
#define PRISMA_TIME(name) ((void)0)
#endif
