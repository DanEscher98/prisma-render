// photo.wgsl for one kind of scene, put together as text. A driver compiles every branch that an override
// switches off (NVIDIA took 283 s with two ray searches in one shader), so what is not used must not be in it.
import { readFileSync } from 'node:fs';

// Levels of the deepest tree in a packet: how many far branches can wait at once.
// A branch's word 3 is the end of its subtree; a leaf has triangles (word 7).
export function depth(bytes) {
  const word = i => bytes.readUInt32LE(4*i);
  const nodes = word(2), count = word(3), ends = [];
  let deepest = 0;
  for (let i = 0; i < count; i++) {
    while (ends.length && ends[ends.length-1] <= i) ends.pop();
    if (word(nodes+8*i+7)) continue;
    ends.push(word(nodes+8*i+3));
    deepest = Math.max(deepest, ends.length);
  }
  return deepest;
}

// `stack`: entries for the ordered search, 0 keeps the stackless one.
// `constants`: overrides whose value is known, now constants the compiler can fold.
// `crop`: [first, last] column to trace. The others say so with a negative square, and Film::ingest
// gives them no samples: the denoiser must not take them for black.
export function variant(code, stack, constants, crop) {
  if (crop) {
    const line = '  if (index >= batch.pixelEnd) { return; }\n';
    if (!code.includes(line)) throw Error('main not found in photo.wgsl');
    code = code.replace(line, () => `${line}  if (index%batch.width < ${crop[0]}u || index%batch.width > ${crop[1]}u) {
    sums[(index-batch.page)*select(1u,3u,(flags() & 2u) != 0u)] = vec4f(0,0,0,-1);
    return;
  }\n`);
  }
  if (stack) {
    const at = code.indexOf('\nfn meshHit('), end = code.indexOf('\n}\n', at);
    if (at < 0 || end < 0) throw Error('meshHit not found in photo.wgsl');
    const ordered = readFileSync(new URL('ordered.wgsl', import.meta.url), 'utf8');
    code = `${code.slice(0, at+1)}const STACK = ${stack}u;\n${ordered}${code.slice(end+3)}`;
  }
  if (constants.packetFlags & 524288) { // curved space: every search of a ray follows its way
    const swap = (from, to) => {
      if (code.split(from).length !== 2) throw Error(`not found in photo.wgsl: ${from}`);
      code = code.replace(from, () => to);
    };
    swap(`    let ground = plane(ray);
    let h = intersect(ray,ground.t,false,s.depth);
`, `    let way = follow(ray,s.depth,false);
    ray = way.ray;
    arrive = way.d;
    run = way.run;
    let ground = way.ground;
    let h = way.hit;
`);
    swap(`    if (plane(shadow).t < q.t || intersect(shadow,q.t,true,s.depth).id != miss ||
        emitter(shadow,q.t-eps).id != miss) { continue; }
`, `    let way = follow(shadow,s.depth,true);
    if (way.ground.t < 1e14 || way.hit.id != miss) { continue; }
    shadow = Ray(o,way.d);
`);
    code += readFileSync(new URL('curved.wgsl', import.meta.url), 'utf8');
  }
  for (const [name, value] of Object.entries(constants)) {
    const line = RegExp(`override ${name}: (\\w+) = \\w+;`);
    if (!line.test(code)) throw Error(`override ${name} not found in photo.wgsl`);
    code = code.replace(line, (_, type) => `const ${name}: ${type} = ${type === 'bool' ? Boolean(value) : `${value}u`};`);
  }
  return code;
}
