// Nearer box first, the farther one on a stack: once something near is hit, most far boxes are never
// opened. Takes the place of meshHit in photo.wgsl, with the same hits, ties included. The tree is stored
// depth first: the first child follows its parent, the second is where the first one's skip pointer
// leads. variant.mjs measures the tree and sets STACK, so the stack cannot overflow.
// Triangles of one leaf. The lowest index wins a tie, whatever the visiting order.
fn leafHit(ray: Ray, initial: Hit, anyHit: bool, first: u32, count: u32, body: u32) -> Hit {
  var hit = initial;
  for (var j = first; j < first+count; j++) {
    let tri = scene[TRI]+36u*j;
    if (scene[tri+3u] == 2u) { continue; } // Kind::Air; CPU traces visible.
    let ab = loadVec(tri+4u);
    let ac = loadVec(tri+8u);
    let p = fixedCross(ray.d,ac);
    let det = fixedDot(ab,p);
    if (abs(det) < 1e-16) { continue; }
    let reciprocal = inv32(det);
    let s = ray.o-loadVec(tri);
    let u = fixedFloat(fixedDot(s,p)*reciprocal);
    if (u < 0 || u > 1) { continue; }
    let q = fixedCross(s,ab);
    let v = fixedFloat(fixedDot(ray.d,q)*reciprocal);
    if (v < 0 || u+v > 1) { continue; }
    let t = fixedFloat(fixedDot(ac,q)*reciprocal);
    if (t > eps && (t < hit.t || (t == hit.t && hit.id != miss && body == hit.body && j < hit.id))) {
      hit = Hit(t,u,v,j,body);
      if (anyHit) { return hit; }
    }
  }
  return hit;
}

// Where the ray enters a box, or -1 if it misses it before `hit`. A supplied upper bound (e.g. a
// floor touching the object) is exclusive, as in Mesh::traceBinary. Once a triangle was hit,
// boxes at that distance stay, for the deterministic triangle tie.
fn boxEnter(b: u32, o: vec3f, inv: vec3f, hit: Hit) -> f32 {
  let x = (loadVec(b)-o)*inv;
  let y = (loadVec(b+4u)-o)*inv;
  let lo = min(x,y);
  let hi = max(x,y);
  let enter = max(max(lo.x,lo.y),max(lo.z,0.0));
  let exitT = min(min(hi.x,hi.y),min(hi.z,hit.t));
  return select(enter,-1.0,enter > exitT || (hit.id == miss && enter >= hit.t));
}

fn meshHit(ray: Ray, initial: Hit, anyHit: bool, begin: u32, end: u32, body: u32) -> Hit {
  var hit = initial;
  if (begin >= end) { return hit; }
  let inv = select(vec3f(-1),vec3f(1),bitcast<vec3u>(ray.d) < vec3u(0x80000000u)) /
            max(abs(ray.d),vec3f(1e-18));
  let nodes = scene[NODE];
  var waiting: array<vec2u,STACK>;
  var held = 0u;
  var i = begin;
  var open = boxEnter(nodes+8u*begin,ray.o,inv,hit) >= 0;
  loop {
    if (!open) {
      if (held == 0u) { break; }
      held--;
      let t = bitcast<f32>(waiting[held].y);
      if (t > hit.t || (t == hit.t && hit.id == miss)) { continue; }
      i = waiting[held].x;
    }
    let b = nodes+8u*i;
    let count = scene[b+7u];
    if (count != 0u) {
      hit = leafHit(ray,hit,anyHit,scene[b+3u],count,body);
      if (anyHit && hit.id != miss) { break; }
      open = false;
      continue;
    }
    let left = i+1u;
    let right = select(scene[b+11u],i+2u,scene[b+15u] != 0u);
    let l = boxEnter(b+8u,ray.o,inv,hit);
    let r = boxEnter(nodes+8u*right,ray.o,inv,hit);
    let both = l >= 0 && r >= 0;
    let first = select(l >= 0,l <= r,both);
    if (both) {
      waiting[held] = vec2u(select(left,right,first),bitcast<u32>(max(l,r)));
      held++;
    }
    i = select(right,left,first);
    open = l >= 0 || r >= 0;
  }
  return hit;
}
