import * as T from "three";
import { makeStrawberry } from "./strawberry.js";
import { makeRaspberry } from "./raspberry.js";
import { strawberryMaterial, raspberryMaterial } from "./materials.js";
const canvas = document.querySelector("canvas");
const renderer = new T.WebGLRenderer({ canvas, antialias: true, alpha: false });
const scene = new T.Scene(),
  camera = new T.OrthographicCamera(-368, 368, 490.5, -490.5, 1, 2400);
camera.position.z = 1100;
scene.background = new T.Color(0xfb9dca);

const berry = makeRaspberry();
berry.children[0].material = raspberryMaterial();
scene.add(berry);
let strawberry,
  active = berry;
export function select(isStrawberry) {
  if (isStrawberry && !strawberry) {
    strawberry = makeStrawberry();
    strawberry.traverse((m) => {
      if (m.isMesh) m.material = strawberryMaterial(m.userData.kind);
    });
    scene.add(strawberry);
  }
  active.visible = false;
  active = isStrawberry ? strawberry : berry;
  active.visible = true;
}
let lastW, lastH;
function resize(w, h) {
  if (w === lastW && h === lastH) return;
  lastW = w;
  lastH = h;
  renderer.setPixelRatio(
    Math.min(3, Math.max(1.5, devicePixelRatio), 2600 / Math.max(w, h)),
  );
  renderer.setSize(w, h, false);
}
export function draw(w, h, s, x, y, yaw, pitch) {
  resize(w, h);
  // Tilt is relative to the horizon.
  const tilt = active === strawberry ? Math.min(1.47, pitch + 0.166) : pitch;
  active.rotation.set(tilt, yaw, 0, "XYZ");
  // Reproject the original mesh, not a scaled bitmap. Pan in world units.
  camera.left = x - w / (2 * s);
  camera.right = x + w / (2 * s);
  camera.bottom = -y - h / (2 * s);
  camera.top = -y + h / (2 * s);
  camera.updateProjectionMatrix();
  renderer.render(scene, camera);
}
