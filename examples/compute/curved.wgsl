// Takes part in photo.wgsl only when the scene has curved space (flag 524288): variant.mjs puts it there, so that flat scenes
// have nothing of it to compile. See Space in studio/atmosphere.hpp.
// How the way of light turns at p, per unit of length.
const SPACE = 71u;
fn bend(p: vec3f, d: vec3f) -> vec3f {
  let k = scene[SPACE];
  var g = vec3f(0);
  if (scene[k] != 0u) {
    let x = p-loadVec(k+4u);
    let r2 = sq(scalar(k+7u));
    if (scene[k] == 1u) { g = 2*x/max(r2-dot(x,x),1e-4*r2); } else { g = -2*x/(r2+dot(x,x)); }
  }
  for (var i = 0u; i < scene[k+1u]; i++) {
    let j = k+8u+8u*i;
    let x = p-loadVec(j);
    let r2 = sq(scalar(j+3u));
    g -= 6*scalar(j+4u)/r2*sq(max(0,1-dot(x,x)/r2))*x;
  }
  return g-dot(g,d)*d;
}
// How far the ray may go as one straight piece; `far` if nothing ahead bends it.
fn piece(p: vec3f, d: vec3f) -> f32 {
  let k = scene[SPACE];
  var step = f32(far);
  if (scene[k] != 0u) { step = min(scalar(k+7u)*.1,.06/max(length(bend(p,d)),1e-9)); }
  for (var i = 0u; i < scene[k+1u]; i++) {
    let j = k+8u+8u*i;
    let x = p-loadVec(j);
    let r = scalar(j+3u);
    let b = dot(x,d);
    let c = dot(x,x)-r*r;
    if (c < 0) { step = min(step,r/(24*max(1,abs(scalar(j+4u))))); continue; }
    let q = b*b-c;
    if (b < 0 && q > 0) { step = min(step,-b-sqrt(q)+.01*r); } // straight up to the lump: its edge bends nothing
  }
  return step;
}
// The ray in straight pieces until it meets something. `ray` is then the last piece, `d` the true direction where it
// ends, and `run` the length of the pieces before.
struct Way { ray: Ray, d: vec3f, run: f32, ground: Ground, hit: Hit }
fn follow(start: Ray, depth: u32, anyHit: bool) -> Way {
  let k = scene[SPACE];
  var p = start.o;
  var d = start.d;
  var run = 0.0;
  var back = 0.0; // each piece begins a little inside the one before, so that no surface slips between them
  for (var n = 0u; n < 400u; n++) {
    let x = length(p-loadVec(k+4u))/scalar(k+7u);
    if ((scene[k] == 1u && x > .999) || (scene[k] == 2u && (x > 50 || n > 120u))) { break; } // the end of space: the sky
    let step = piece(p,d);
    let last = step >= far;
    var half = d;
    var turned = d;
    if (!last) {
      half = unit(d+bend(p,d)*(step*.5));
      turned = unit(d+bend(p+d*(step*.5),half)*step);
    }
    let ray = Ray(p-half*back,half);
    let size = step+back;
    let ground = plane(ray);
    let hit = intersect(ray,min(ground.t,size),anyHit,depth);
    if (last || hit.id != miss || ground.t < size) {
      return Way(ray,unit(mix(d,turned,min(1,min(hit.t,ground.t)/size))),run,ground,hit);
    }
    p += half*step;
    d = turned;
    run += step;
    back = 4*eps;
  }
  return Way(Ray(p,d),d,run,Ground(far,vec3f(0,1,0)),Hit(far,0,0,miss,miss));
}
