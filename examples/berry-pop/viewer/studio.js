import * as T from "three";

// Static lat-long radiance, generated once. No file, network, or per-frame capture.
// Directions in the fixed studio frame (+Z faces the orthographic camera).
function makeStudio() {
  const width = 256,
    height = 128;
  const pixels = new Uint16Array(width * height * 4);
  const cards = [
    // center, horizontal/vertical half size, linear RGB radiance
    [[-0.65, 0.72, 0.48], 0.83, 0.61, [3.4, 2.85, 2.67]],
    [[0.96, 0.2, -0.28], 0.22, 0.85, [1.65, 0.63, 1.26]],
  ];
  const lights = cards.map(([center, w, h, color]) => {
    const axis = new T.Vector3(...center).normalize();
    const right = new T.Vector3(axis.z, 0, -axis.x).normalize();
    const up = axis.clone().cross(right);
    return { axis, right, up, w, h, color };
  });
  const ray = new T.Vector3();
  for (let y = 0; y < height; y++) {
    const lat = Math.PI * ((y + 0.5) / height - 0.5);
    for (let x = 0; x < width; x++) {
      const lon = 2 * Math.PI * ((x + 0.5) / width - 0.5);
      ray.set(
        Math.sin(lon) * Math.cos(lat),
        Math.sin(lat),
        Math.cos(lon) * Math.cos(lat),
      );
      const floor = 0.5 - 0.5 * ray.y;
      const rgb = [
        0.12 + 0.16 * floor,
        0.1 + 0.015 * floor,
        0.12 + 0.08 * floor,
      ];
      for (const { axis, right, up, w, h, color } of lights) {
        const z = ray.dot(axis);
        if (z <= 0) continue;
        const u = ray.dot(right) / (z * w),
          v = ray.dot(up) / (z * h);
        const radius = Math.hypot(u * u, v * v);
        const weight = 1 - T.MathUtils.smoothstep(radius, 0.31, 1.83);
        for (let i = 0; i < 3; i++) rgb[i] += color[i] * weight;
      }
      const base = (y * width + x) * 4;
      for (let i = 0; i < 3; i++)
        pixels[base + i] = T.DataUtils.toHalfFloat(rgb[i]);
      pixels[base + 3] = T.DataUtils.toHalfFloat(1);
    }
  }
  const texture = new T.DataTexture(
    pixels,
    width,
    height,
    T.RGBAFormat,
    T.HalfFloatType,
  );
  texture.wrapS = T.RepeatWrapping;
  texture.minFilter = texture.magFilter = T.LinearFilter;
  texture.needsUpdate = true;
  return texture;
}

export const studioUniforms = {
  environment: { value: makeStudio() },
  useStudio: { value: true },
};
export const studioGLSL = `
 uniform sampler2D environment;
 uniform bool useStudio;
 vec3 studioLight(vec3 color,vec3 normal,vec3 body,float fill){
  if(!useStudio)return color;
  vec3 ray=reflect(vec3(0.,0.,-1.),normal);
  vec2 uv=vec2(atan(ray.x,ray.z)*.159154943,asin(clamp(ray.y,-1.,1.))*.318309886)+.5;
  vec3 radiance=texture2D(environment,uv).rgb;
  // Match the lacquer's approximate transfer curve. Soften the directional
  // contrast with a body-coloured return, not a white wash over the gel.
  vec3 base=mix(color*color,body*body,fill);
  float fresnel=.035+.15*pow(1.-clamp(normal.z,0.,1.),4.);
  return sqrt(base*(1.-fresnel)+radiance*fresnel);
 }
`;
