#pragma once
#include "photo.hpp"
#include <bit>
#include <filesystem>
#include <optional>
#include <unistd.h>

namespace workbench {
// A character, a creature, the smoke: a part of the scene that may change
// between renders of the same set. `hash` stands for everything it is made of.
struct Mover {
  std::string name, hash; // name in hexadecimal, as the front end sends it
  int id = 0;             // 1..64; its bit is id - 1. Several may share one.
  uint64_t bit() const { return uint64_t(1) << (id - 1); }
};

// What one render keeps and what it may take from an earlier one. The front
// end fills the first part; the render fills the second.
struct Reuse {
  std::string key, base, save; // paths are empty when not asked for
  std::vector<Mover> movers;

  bool accepted = false, saved = false;
  std::string note; // why the base was refused or the film not kept
  size_t traced = 0, reused = 0;
  int pilot = 0;
  std::vector<std::string> changed; // names of movers
  std::vector<unsigned char> mask;  // pixels traced again

  static Reuse read(Reader &r) {
    Reuse next;
    next.key = r.read<std::string>();
    next.base = decodePath(r.read<std::string>());
    next.save = decodePath(r.read<std::string>());
    next.movers = readMovers(r);
    r.end();
    return next;
  }
  static std::vector<Mover> readMovers(Reader &r) {
    std::vector<Mover> list(r.count(1 << 20));
    for (auto &m : list) {
      m.id = r.count(64);
      if (!m.id)
        throw std::invalid_argument("a mover needs a bit");
      m.name = r.read<std::string>();
      m.hash = r.read<std::string>();
    }
    return list;
  }
};

// The sums of a finished frame, before the denoiser, and the movers each pixel
// met. One line of text, then the arrays: only the columns that were sampled.
struct KeptFilm {
  static constexpr const char *magic = "PRISMA-FILM", *version = "2";
  std::string key, world; // the set and recipe; what the worker derives from the scene
  int width = 0, spp = 0, from = 0, columns = 0, pilot = 0, lights = 0;
  float tolerance = 0; // the largest that pixels in it were reused with
  bool guides = false, coverage = false;
  std::vector<Mover> movers;
  std::vector<V> sum, head; // head: of the first `pilot` samples alone
  std::vector<V> parts;     // of `sum`, the share of each dimmer: `lights` for each pixel
  std::vector<float> moment, hits, spreads; // spreads: see Film
  std::vector<PhotoSet::Features> features;
  std::vector<uint64_t> touch;

  // Values that depend on the whole scene and reach every path. The front end
  // cannot see them, so they are compared here.
  static std::string derived(const PhotoSet &set) {
    uint64_t h = 0xcbf29ce484222325ull;
    auto add = [&](uint32_t word) { h = (h ^ word) * 0x100000001b3ull; };
    const float probe = 1e6f; // reads back the rounding of `away`
    add(std::bit_cast<uint32_t>(set.world->away(V(probe))));
    add(set.world->instanced());
    add(uint32_t(set.boxes.size()));
    if (set.haze)
      for (V v : {set.haze.box.lo, set.haze.box.hi})
        for (int k = 0; k < 3; ++k)
          add(std::bit_cast<uint32_t>(v[k]));
    std::ostringstream text;
    text << std::hex << h;
    return text.str();
  }
  size_t pixels() const { return size_t(columns) * width; }
  uint64_t bytes() const {
    return uint64_t(pixels()) * ((2 + lights) * sizeof(V) + (lights ? lights + 1 : 0) * sizeof(float) + sizeof(float) + sizeof(uint64_t) +
                                 guides * sizeof(PhotoSet::Features) + coverage * sizeof(float));
  }
  template <class Array> static void put(std::ostream &out, const Array &a) {
    out.write(reinterpret_cast<const char *>(a.data()),
              std::streamsize(a.size() * sizeof(a[0])));
  }
  template <class Array> static void get(std::istream &in, Array &a, size_t n) {
    a.resize(n);
    in.read(reinterpret_cast<char *>(a.data()), std::streamsize(n * sizeof(a[0])));
  }
  // The file appears whole or not at all, also with several engines at work.
  void write(const std::string &path) const {
    const std::string draft = path + "." + std::to_string(getpid()) + ".part";
    std::error_code ignored;
    {
      std::ofstream out(draft, std::ios::binary);
      out << magic << ' ' << version << ' ' << key << ' ' << world << ' ' << width << ' ' << spp
          << ' ' << from << ' ' << columns << ' ' << pilot << ' ' << tolerance << ' ' << guides << ' ' << coverage << ' '
          << lights << ' ' << movers.size();
      for (const auto &m : movers)
        out << ' ' << m.id << ' ' << m.name << ' ' << m.hash;
      out << '\n';
      put(out, sum);
      put(out, head);
      put(out, moment);
      put(out, touch);
      put(out, features);
      put(out, hits);
      put(out, parts);
      put(out, spreads);
      out.close();
      if (!out) {
        std::filesystem::remove(draft, ignored);
        throw std::runtime_error("cannot write the film");
      }
    }
    std::error_code failed;
    std::filesystem::rename(draft, path, failed);
    if (failed) {
      std::filesystem::remove(draft, ignored);
      throw std::runtime_error("cannot write the film: " + failed.message());
    }
  }
  // Throws the reason when the file cannot stand in for `like`.
  void read(const std::string &path, const KeptFilm &like) {
    std::ifstream in(path, std::ios::binary);
    std::string line;
    if (!in || !std::getline(in, line))
      throw std::runtime_error("unreadable film");
    Reader r(line);
    if (r.read<std::string>() != magic || r.read<std::string>() != version)
      throw std::runtime_error("film of another version");
    key = r.read<std::string>();
    world = r.read<std::string>();
    width = r.count(16384);
    spp = r.count(256);
    from = r.count(16384);
    columns = r.count(16384);
    pilot = r.count(256);
    tolerance = r.number();
    guides = r.count(1);
    coverage = r.count(1);
    lights = r.count(Scene::maxDimmers);
    movers = Reuse::readMovers(r);
    if (key != like.key || world != like.world || width != like.width || spp != like.spp ||
        from != like.from || columns != like.columns ||
        lights != like.lights)
      throw std::runtime_error("film of another set, view or recipe");
    if ((like.guides && !guides) || (like.coverage && !coverage))
      throw std::runtime_error("film without the denoiser's guides or alpha");
    if (pilot < 1 || pilot > spp)
      throw std::runtime_error("damaged film");
    if (tolerance > like.tolerance)
      throw std::runtime_error("film reused with a larger tolerance");
    const auto start = in.tellg();
    in.seekg(0, std::ios::end);
    if (uint64_t(in.tellg() - start) != bytes())
      throw std::runtime_error("film cut short");
    in.seekg(start);
    get(in, sum, pixels());
    get(in, head, pixels());
    get(in, moment, pixels());
    get(in, touch, pixels());
    get(in, features, guides ? pixels() : 0);
    get(in, hits, coverage ? pixels() : 0);
    get(in, parts, pixels() * lights);
    get(in, spreads, lights ? pixels() * (lights + 1) : 0);
    if (!in)
      throw std::runtime_error("film cut short");
  }
};
} // namespace workbench
