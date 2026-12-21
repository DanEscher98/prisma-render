import fs from "node:fs";
import { makeRaspberry } from "./raspberry.js";
import { makeStrawberry } from "./strawberry.js";
for (const [i, obj] of [makeRaspberry(), makeStrawberry()].entries()) {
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
