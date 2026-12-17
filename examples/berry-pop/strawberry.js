import * as T from "three";
const { sin, cos, PI, exp, sqrt } = Math,
  tau = 2 * PI,
  V = T.Vector3;

// Double curvature: broad rounded shoulders over a softer, centered point.
function surface(t, a) {
  const c = cos(t),
    s = sin(t),
    r = 246 * s * (1 + 0.395 * c);
  return new V(
    r * sin(a),
    270 * c - 26 - 21 * exp(-18 * t * t),
    0.93 * r * cos(a),
  );
}
function frame(t, a) {
  const p = surface(t, a),
    right = new V(cos(a), 0, -0.93 * sin(a)).normalize();
  const up = surface(t - 0.0001, a)
    .sub(surface(t + 0.0001, a))
    .normalize();
  const n = right.clone().cross(up).normalize();
  return { p, right, n, up: n.clone().cross(right) };
}
function mesh(geometry, kind) {
  const m = new T.Mesh(geometry);
  m.userData.kind = kind;
  return m;
}
function patch(parent, name, kind, cols, rows, sample, loop = true) {
  const stride = loop ? cols : cols + 1;
  const pos = [],
    data = [],
    indices = [];
  for (let j = 0; j <= rows; j++)
    for (let i = 0; i < stride; i++) {
      const [p, d] = sample(i / cols, j / rows);
      pos.push(p.x, p.y, p.z);
      data.push(d.x, d.y, d.z);
      if (j < rows && i < cols) {
        const a = j * stride + i,
          b = j * stride + ((i + 1) % stride);
        indices.push(a, a + stride, b, b, a + stride, b + stride);
      }
    }
  const geo = new T.BufferGeometry();
  geo.setAttribute("position", new T.Float32BufferAttribute(pos, 3));
  geo.setAttribute("detail", new T.Float32BufferAttribute(data, 3));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  if (!parent) return geo;
  const m = mesh(geo, kind);
  m.name = name;
  parent.add(m);
  return m;
}

export function makeStrawberry() {
  const fruit = new T.Group();
  fruit.name = "strawberry";
  const pits = [];
  // Alternating half-cell offsets keep every latitude mirror-symmetric.
  const rings = [
    [0.54, 14],
    [0.83, 18],
    [1.09, 20],
    [1.34, 20],
    [1.59, 18],
    [1.84, 16],
    [2.1, 14],
    [2.37, 11],
    [2.66, 7],
  ];
  for (const [i, [t, count]] of rings.entries()) {
    for (let k = 0; k < count; k++) {
      const a = (tau * (k + (i % 2) * 0.5)) / count;
      pits.push({ ...frame(t, a), size: Math.min(1, 1.38 - 0.22 * t) });
    }
  }
  let near;
  patch(fruit, "ruby", 0, 384, 288, (u, v) => {
    const { p, n } = frame(PI * v, tau * u);
    if (u === 0) near = pits.filter((q) => Math.abs(q.p.y - p.y) < 48);
    let depth = 0;
    for (const q of near) {
      const x = p.x - q.p.x,
        y = p.y - q.p.y,
        z = p.z - q.p.z;
      if (x * x + y * y + z * z > 2304) continue;
      const dot = (d) => x * d.x + y * d.y + z * d.z;
      const h =
        ((dot(q.right) / 20) ** 2 + (dot(q.up) / 27) ** 2) / (q.size * q.size);
      depth +=
        q.size * (7.4 * exp(-1.43 * h) - 1.3 * exp(-2.35 * (h - 1.13) ** 2));
    }
    return [p.addScaledVector(n, -depth), n];
  });
  // Single indexed mesh of little amber pips.
  const pipGeo = new T.BufferGeometry(),
    tri = [];
  const attrs = { position: [], normal: [], detail: [] };
  for (const { p, n, right, up, size } of pits) {
    const pip = patch(null, "pip", 1, 20, 16, (u, v) => {
      const a = tau * u,
        h = cos(PI * v),
        r = sin(PI * v) * (1 + 0.23 * h);
      const point = p
        .clone()
        .addScaledVector(n, size * (-6.35 + 2.75 * h * h + 5.1 * r * cos(a)))
        .addScaledVector(up, size * h * 12)
        .addScaledVector(right, size * r * 6.25 * sin(a));
      return [point, new V(h, r * cos(a), 0)];
    });
    const base = attrs.position.length / 3;
    for (const k in attrs) attrs[k].push(...pip.attributes[k].array);
    for (const i of pip.index.array) tri.push(i + base);
  }
  for (const k in attrs)
    pipGeo.setAttribute(k, new T.Float32BufferAttribute(attrs[k], 3));
  pipGeo.setIndex(tri);
  const pips = mesh(pipGeo, 1);
  pips.name = "pips";
  fruit.add(pips);

  // Folded, lacquered calyx. The leaves curve away from the stem and back to the skin.
  const crown = new T.Group();
  crown.name = "crown";
  fruit.add(crown);
  for (let j = 0; j < 7; j++) {
    const a = (tau * j) / 7,
      front = cos(a),
      len = 201 + 6 * front + 12 * sin(a) ** 2;
    patch(
      crown,
      "leaf" + j,
      2,
      30,
      46,
      (u, v) => {
        const x = 2 * u - 1,
          d = len * v;
        const width =
          (51 + 8 * front) * sin(PI * v) ** 0.82 * (1.35 - 0.57 * v);
        const w = width * x;
        const lift = sin(PI * v) * (41 - 7 * front);
        const y =
          225 +
          lift +
          (-21 - 9 * front) * v * v -
          14 * x * x * sin(PI * v) +
          4 * exp(-x * x * 60) * sin(PI * v);
        return [
          new V(sin(a) * d + cos(a) * w, y, cos(a) * d - sin(a) * w),
          new V(x, v, front),
        ];
      },
      false,
    );
  }
  patch(crown, "stem", 3, 32, 40, (u, v) => {
    const r = (21 - 7 * v) * sqrt(Math.min(1, 15 * (1 - v)));
    return [
      new V(
        36 * v * v + r * sin(tau * u),
        214 + 101 * v,
        9 * v + r * cos(tau * u),
      ),
      new V(0, v, 0),
    ];
  });
  return fruit;
}
