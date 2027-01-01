"""Curved space: rays follow the shortest way. Needs Node, webgpu and an adapter (--allow-software for an emulated one).

In a hyperbolic ball, a camera away from the centre sees what it would see from the centre after the whole world was moved
by the isometry that takes it there. From the centre the ways are straight lines, so today's straight rays draw that world.
"""
import argparse
import json
import math
from pathlib import Path
import struct
from tempfile import TemporaryDirectory

from check_batch import pixels, prisma

SIDE = 96
COLOURS = [(1, .1, .1), (.1, 1, .1), (.1, .2, 1), (1, .8, .1), (.9, .1, 1), (.1, .9, .9), (.8, .8, .8)]
# centres and radii in metres, in a ball of 1 m; the camera is at (0, 0, .5) and looks along -z
BALLS = [((-.35, .1, -.1), .12), ((.3, -.15, .1), .1), ((0, .3, -.35), .15), ((.05, -.3, -.5), .16), ((-.5, -.35, -.3), .15),
         ((.55, .3, -.3), .15), ((.02, .02, -.75), .1)]


def moved(c, x):
    """The isometry of the ball that takes c to the centre, without turning."""
    cx, cc, xx = sum(a*b for a, b in zip(c, x)), sum(a*a for a in c), sum(a*a for a in x)
    return [((1 - cc)*b - (1 - 2*cx + xx)*a)/(1 - 2*cx + cc*xx) for a, b in zip(c, x)]


def model(path, place, grey=None):
    """Spheres as a glTF: glowing in their colour, or of one grey."""
    data, out = b'', dict(asset=dict(version='2.0'), scene=0, scenes=[dict(nodes=[])], nodes=[], meshes=[], materials=[], accessors=[], bufferViews=[])
    rows, columns = 40, 80
    for i, (centre, r) in enumerate(BALLS):
        points = [place([c + r*v for c, v in zip(centre, (math.sin(a)*math.cos(b), math.cos(a), math.sin(a)*math.sin(b)))])
                  for a in (math.pi*k/rows for k in range(rows + 1)) for b in (2*math.pi*k/columns for k in range(columns + 1))]
        w = columns + 1
        index = [q for y in range(rows) for x in range(columns) for q in (y*w + x, y*w + x + 1, (y + 1)*w + x + 1, y*w + x, (y + 1)*w + x + 1, (y + 1)*w + x)]
        for raw, kind, component, n, more in (
                (b''.join(struct.pack('<3f', *p) for p in points), 'VEC3', 5126, len(points), dict(min=[min(a) for a in zip(*points)], max=[max(a) for a in zip(*points)])),
                (struct.pack(f'<{len(index)}I', *index), 'SCALAR', 5125, len(index), {})):
            out['bufferViews'].append(dict(buffer=0, byteOffset=len(data), byteLength=len(raw)))
            out['accessors'].append(dict(bufferView=len(out['bufferViews']) - 1, componentType=component, count=n, type=kind, **more))
            data += raw
        out['materials'].append(dict(doubleSided=True, pbrMetallicRoughness=dict(baseColorFactor=[0, 0, 0, 1] if grey is None else [grey, grey, grey, 1], metallicFactor=0, roughnessFactor=1),
                                     emissiveFactor=COLOURS[i] if grey is None else [0, 0, 0]))
        out['meshes'].append(dict(primitives=[dict(attributes=dict(POSITION=2*i), indices=2*i + 1, material=i)]))
        out['nodes'].append(dict(mesh=i))
        out['scenes'][0]['nodes'].append(i)
    out['buffers'] = [dict(byteLength=len(data), uri=path.stem + '.bin')]
    path.with_suffix('.bin').write_bytes(data)
    path.write_text(json.dumps(out))


def main(allow):
    with TemporaryDirectory() as tmp:
        folder = Path(tmp)
        eye = (0, 0, .5)
        model(folder / 'ball.gltf', lambda p: p)
        model(folder / 'moved.gltf', lambda p: moved(eye, p))
        model(folder / 'grey.gltf', lambda p: p, grey=.6)
        model(folder / 'white.gltf', lambda p: p, grey=1)
        for name, source, z in (('ball', 'ball', 500), ('moved', 'moved', 0), ('grey', 'grey', 900), ('white', 'white', 900)):
            (folder / f'{name}.json').write_text(json.dumps(dict(version=1, **{'import': source + '.gltf'},
                                                                 camera=dict(eye=[0, 0, z], target=[0, 0, z - 100], fov=75))))
        dark = dict(gain=0, lights=[], floor_radius=0, bounces=1, denoise=False, blue_noise=True)
        day = dict(sky=dict(elevation=40, azimuth=30, size=3), lights=[], floor_radius=0, bounces=4, denoise=False, blue_noise=True)
        lump = lambda s: dict(lumps=[dict(center=[0, 0, 0], radius=800, strength=s)])
        # the same light from everywhere, so white balls send back the same as the sky however the ways bend
        (folder / 'even.hdr').write_bytes(b'#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 8\n' + bytes([128, 128, 128, 128])*32)
        even = dict(hdri=str(folder / 'even.hdr'), lights=[], floor_radius=0, bounces=24, denoise=False, blue_noise=True)
        frames = [('even-flat', 'white', even), ('even-lump', 'white', dict(even, space=lump(.5))), ('curved', 'ball', dict(dark, space=dict(model='ball', radius=1000))), ('exact', 'moved', dark), ('straight', 'ball', dark),
                  ('flat', 'grey', day), ('zero', 'grey', dict(day, space=lump(0))), ('lump', 'grey', dict(day, space=lump(.5)))]
        (folder / 'list.json').write_text(json.dumps(dict(photo=dark, frames=[dict(scene=s + '.json', out=n + '.png', photo=look) for n, s, look in frames])))
        size = ['--width', str(SIDE), '--height', str(SIDE), '--spp', '16']
        code, lines, errors = prisma('batch', str(folder / 'list.json'), *size, *(['--allow-software'] if allow else []))
        assert code == 0, (lines, errors)
        picture = {n: [x for row in pixels((folder / f'{n}.png').read_bytes(), SIDE) for x in row] for n, *_ in frames}

        def same(a, b):
            """RMS, and the share of values within 2."""
            d = [abs(x - y) for x, y in zip(picture[a], picture[b])]
            return (sum(x*x for x in d)/len(d))**.5, sum(x <= 2 for x in d)/len(d)

        pairs = {p: same(*p) for p in (('curved', 'exact'), ('straight', 'exact'), ('zero', 'flat'), ('lump', 'flat'))}
        print({' / '.join(k): (round(v[0], 2), round(v[1], 4)) for k, v in pairs.items()})
        assert pairs['curved', 'exact'][1] > .97 and pairs['curved', 'exact'][0] < pairs['straight', 'exact'][0]/8, pairs
        assert pairs['zero', 'flat'][0] < .5, pairs
        assert pairs['lump', 'flat'][0] > 5, pairs
        mean = {k: sum(picture[k])/len(picture[k]) for k in ('even-flat', 'even-lump')}  # the material loses some 3%, in flat space too
        print('white under an even sky:', {k: round(v, 2) for k, v in mean.items()}, 'of', max(picture['even-flat']))
        assert abs(mean['even-lump'] - mean['even-flat']) < 1 and max(picture['even-lump']) < max(picture['even-flat']) + 8, mean
        # without a GPU, and with what it cannot do, it says so
        (folder / 'look.json').write_text(json.dumps(dict(dark, space=lump(1))))
        code, lines, _ = prisma('render', str(folder / 'grey.json'), '--photo', str(folder / 'look.json'), *size, '--out', str(folder / 'no.png'))
        assert code and 'needs the GPU' in str(lines), lines
    print('PASS: curved rays, an even lump changes nothing, refusals')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--allow-software', action='store_true')
    main(parser.parse_args().allow_software)
