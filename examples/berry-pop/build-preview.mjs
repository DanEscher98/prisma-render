import { copyFileSync, mkdirSync } from "node:fs";
const dest = new URL("../../build/preview/", import.meta.url);
mkdirSync(dest, { recursive: true });
function copy(file, name = file.split("/").pop()) {
  copyFileSync(new URL(file, import.meta.url), new URL(name, dest));
}
for (const name of [
  "app.js",
  "index.html",
  "scene.js",
  "materials.js",
  "studio.js",
])
  copy("viewer/" + name);
for (const name of ["raspberry.js", "strawberry.js", "../../viewer/camera.mjs"])
  copy(name);
for (const name of ["three.core.min.js", "three.module.min.js"])
  copy("node_modules/three/build/" + name);
copy("node_modules/three/LICENSE", "three.LICENSE.txt");
