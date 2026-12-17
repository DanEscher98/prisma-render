import fs from "node:fs";
import * as T from "three";
import { makeStrawberry } from "./strawberry.js";
const berry = new T.Group();
berry.position.set(-11, -2.5, 0);

// Centers in the frontal calibration frame; depth follows the shell curvature.
const edge = [
  [387, 302, 0, 63],
  [457, 313, 10, 71],
  [524, 361, 0, 71],
  [559, 433, 0, 67],
  [550, 519, 5, 72],
  [545, 584, -6, 72],
  [514, 631, 0, 68],
  [463, 681, 0, 62],
  [395, 699, 4, 63],
  [337, 691, 2, 70],
  [280, 657, 6, 77],
  [211, 606, 0, 78],
  [170, 546, 0, 73],
  [160, 466, 2, 73],
  [192, 400, 0, 73],
  [285, 341, 0, 73],
];
const middle = [
  [286, 344, 121, 77],
  [389, 299, 113, 70],
  [460, 314, 104, 73],
  [527, 411, 116, 71],
  [549, 527, 103, 72],
  [462, 655, 105, 74],
  [282, 649, 114, 82],
  [248, 585, 161, 79],
  [225, 485, 155, 75],
  [170, 468, 84, 76],
  [200, 407, 93, 74],
  [177, 548, 84, 74],
  [331, 681, 97, 72],
  [400, 684, 97, 67],
];
const face = [
  [442, 375, 167, 74],
  [508, 451, 164, 77],
  [346, 456, 205, 76],
  [389, 544, 208, 81],
  [427, 619, 164, 81],
];
const cells = [
  ...edge,
  ...middle,
  ...face,
  ...[...middle, ...face].map(([x, y, z, r]) => [x, y, -z, r]),
];
for (const cell of cells) {
  const z = Math.abs(cell[2]);
  if (z > 50) cell[3] += z > 130 ? 10 : 6;
}
function makeSkin() {
  const geometry = new T.SphereGeometry(1, 72, 52);
  const positions = [],
    indices = [],
    ids = [];
  const a = new T.Vector3(),
    b = new T.Vector3();
  const centers = cells.map(([x, y, z]) => new T.Vector3(x - 357, 493 - y, z));
  for (let [i, [x, y, z, r]] of cells.entries()) {
    const start = ids.length,
      c = centers[i];
    const near = centers
      .map((p, j) => {
        const d = p.distanceTo(c);
        return {
          dir: p.clone().sub(c).normalize(),
          limit: (d + r - cells[j][3]) * 0.5 + 12,
          d,
        };
      })
      .filter((o) => o.d > 0 && o.d < 2.1 * r);
    for (let k = 0; k < geometry.attributes.position.count; k++) {
      a.fromBufferAttribute(geometry.attributes.position, k);
      let radius =
        r *
        (1 +
          0.019 * Math.sin(a.x * 4 + i) * Math.cos(a.y * 4 - i) +
          0.022 * a.y * a.x);
      for (const { dir, limit } of near) {
        const t = a.dot(dir);
        if (t < 0.08) continue;
        const plane = limit / t;
        const s = 41;
        radius =
          Math.min(radius, plane) -
          Math.max(0, s - Math.abs(radius - plane)) ** 2 / (4 * s);
      }
      b.copy(a).multiplyScalar(radius).add(c);
      positions.push(...b.toArray());
      ids.push(i);
    }
    for (let idx of geometry.index.array) indices.push(idx + start);
  }
  const skin = new T.BufferGeometry();
  skin.setIndex(indices);
  skin.setAttribute("position", new T.Float32BufferAttribute(positions, 3));
  skin.setAttribute("cell", new T.Float32BufferAttribute(ids, 1));
  skin.computeVertexNormals();
  return skin;
}
berry.add(new T.Mesh(makeSkin()));
berry.add(
  new T.Mesh(
    new T.SphereGeometry(185, 60, 40),
    new T.MeshBasicMaterial({ color: 0xd10712 }),
  ),
);
for (const [i, obj] of [berry, makeStrawberry()].entries()) {
  obj.rotation.x = i * 0.166;
  obj.updateMatrixWorld(true);
  const file = fs.openSync("build/" + i + ".mesh", "w");
  obj.traverse((m) => {
    if (!m.isMesh) return;
    const g = m.geometry.clone().applyMatrix4(m.matrixWorld);
    const p = g.attributes.position,
      n = g.attributes.normal;
    const k = m.userData.kind || 0;
    console.log(i, m.name, k, p.count, g.index.count / 3);
    for (const a of [
      new Uint32Array([p.count, g.index.count, k]),
      p.array,
      n.array,
      new Uint32Array(g.index.array),
    ])
      fs.writeSync(file, a);
    if (k === 2) fs.writeSync(file, g.attributes.detail.array);
  });
  fs.closeSync(file);
}
