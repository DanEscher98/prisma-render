#include <prisma/render.hpp>
#include <cassert>
#include <iostream>
#include <iterator>

using namespace prisma;

static Finish matte(const Vertex &, Kind) { return {{.4f, .25f, .08f}, {}}; }

static std::string bytes(const std::string &path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}

int main() {
  Mesh m;
  try {
    m.build();
    return 1;
  } catch (const std::runtime_error &) {
  }
  for (int layer = 0; layer < 8; ++layer) {
    float z = 1.f - layer;
    int start = m.put({{-.7f, -.7f, z}});
    m.put({{.7f, -.7f, z}});
    m.put({{0, .7f, z}});
    m.face(start, start + 1, start + 2, layer ? Solid : Air);
  }
  m.build();
  Ray ray{{0, 0, 2}, {0, 0, -1}};
  Hit front = m.trace(ray);
  assert(front.id >= 0 && m.faces[front.id].kind == Solid);
  assert(abs(front.t - 2.f) < 1.e-5f);
  assert(abs(m.sample(front).n.z - 1.f) < 1.e-5f);
  assert(m.trace(ray, 1u << Air).t < front.t);
  assert(m.trace(ray, solid, 1.5f).id < 0);
  assert(m.trace({{3, 3, 2}, ray.d}).id < 0);

  Studio studio(m, matte);
  studio.ambient = V(.7f);
  render(m, studio, {}, 2.f, 32, 4, 1, "build/single.ppm");
  render(m, studio, {}, 2.f, 32, 4, 3, "build/multi.ppm");
  auto image = bytes("build/single.ppm");
  const std::string header = "P6\n32 32\n255\n";
  assert(image.starts_with(header) && image.size() == header.size() + 32 * 32 * 3);
  assert(image[header.size()] == 0 && image[header.size() + (16 * 32 + 16) * 3] != 0);
  assert(image == bytes("build/multi.ppm"));
  std::cout << "PASS: BVH, masks, normals, PPM and thread determinism\n";
}
