"""prisma batch: the list, what is kept, and that one bad scene does not stop the rest. No GPU needed.

With --allow-software it also draws on an emulated adapter and compares with single renders, byte for byte.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'studio'))
import batch
import device

SCENE = dict(
    version=1,
    camera=dict(eye=[170, 145, 350], target=[0, 48, 0], fov=32),
    materials={'matte': dict(color=[.65, .32, .12], metal=0, rough=.62)},
    parts={'box': dict(shape='box', size=[70, 84, 63], pos=[-20, 42, 0], material='matte')},
)
LOOK = dict(bounces=3, denoise=True, blue_noise=True)
SIZE = ['--width', '18', '--height', '32', '--spp', '4']


def write(folder):
    """Three scenes, two looks that differ in what the GPU returns, and one scene that is not there."""
    frames = []
    for i in range(3):
        scene = json.loads(json.dumps(SCENE))
        scene['parts']['box']['pos'][0] += 15*i
        (folder / f's{i}.json').write_text(json.dumps(scene))
        frames.append(dict(scene=f's{i}.json', out=f'out/s{i}.png'))
    frames[1]['photo'] = dict(LOOK, detail=True)
    frames.insert(1, dict(scene='missing.json', out='out/missing.png'))
    (folder / 'look.json').write_text(json.dumps(LOOK))
    (folder / 'list.json').write_text(json.dumps(dict(photo='look.json', frames=frames)))


def refused(folder, text, **change):
    (folder / 'bad.json').write_text(json.dumps(dict(dict(photo=LOOK, frames=[dict(scene='s0.json', out='a.png')]), **change)))
    try:
        batch.plan(folder / 'bad.json')
    except ValueError as error:
        assert text in str(error), error
    else:
        raise AssertionError(f'expected {text}')


def test_plan(folder):
    jobs = batch.plan(folder / 'list.json')
    assert [j['out'].name for j in jobs] == ['s0.png', 'missing.png', 's1.png', 's2.png']
    assert jobs[0]['photo'] == LOOK and 'detail' not in jobs[0]['photo'] and jobs[2]['photo']['detail']
    refused(folder, 'expected a list', frames=[])
    refused(folder, 'two frames write', frames=[dict(scene='s0.json', out='a.png'), dict(scene='s1.json', out='./a.png')])
    refused(folder, 'a .png', frames=[dict(scene='s0.json', out='a.exr')])
    refused(folder, 'photo settings', photo=None)


def test_streams():
    """One process per readback format, and a fresh one after a failure."""
    made = []

    class Stream:
        def __init__(self, *_, **__):
            made.append(self)
            self.broken = len(made) == 1

        def push(self, packet, size):
            if self.broken:
                raise ValueError('lost')
            return bytes(size), {}

        def close(self):
            self.closed = True

    with patch.object(device, 'PhotoStream', Stream):
        b = batch.Batch(None, 2, 3, 1, 1)
        try:
            b.expose(b'', LOOK)
        except ValueError:
            pass
        assert made[0].closed
        assert len(b.expose(b'', LOOK)[0]) == 2*3*16 and len(b.expose(b'', LOOK)[0]) == 2*3*16
        assert len(b.expose(b'', dict(LOOK, detail=True))[0]) == 2*3*48
        assert len(made) == 3


def prisma(*args, **env):
    run = subprocess.run([ROOT / 'prisma', *args], capture_output=True, text=True, env=dict(os.environ, **env))
    return run.returncode, [json.loads(line) for line in run.stdout.splitlines()], run.stderr


def pixels(png, width):
    """Rows of our own RGB PNGs, undoing the filters they use."""
    data, at = b'', 8
    while at < len(png):
        size = int.from_bytes(png[at:at + 4], 'big')
        if png[at + 4:at + 8] == b'IDAT':
            data += png[at + 8:at + 8 + size]
        at += size + 12
    data, rows, above = zlib.decompress(data), [], bytes(3*width)
    for start in range(0, len(data), 3*width + 1):
        kind, row = data[start], bytearray(data[start + 1:start + 3*width + 1])
        assert kind in (0, 1, 2), kind
        for i in range(len(row)):
            row[i] = (row[i] + (0, row[i - 3] if i > 2 else 0, above[i])[kind]) & 255
        rows.append(row)
        above = row
    return rows


def test_pictures(folder):
    """An emulated adapter needs most of a minute to compile the shader, in every process: run them side by side."""
    command = ['batch', str(folder / 'list.json'), *SIZE, '--workers', '2', '--allow-software']

    def single(i):
        look = folder / f'look{i}.json'
        look.write_text(json.dumps(dict(LOOK, detail=True) if i == 1 else LOOK))
        return prisma('render', str(folder / f's{i}.json'), '--photo', str(look), *SIZE,
                      '--device', 'gpu', '--allow-software', '--out', str(folder / f'single{i}.png'))

    with ThreadPoolExecutor(3) as pool:
        whole, singles = pool.submit(prisma, *command), {i: pool.submit(single, i) for i in (1, 2)}
    code, lines, errors = whole.result()
    assert code == 1 and (lines[-1]['rendered'], lines[-1]['failed']) == (3, 1), (lines, errors)
    for i, run in singles.items():
        assert run.result()[0] == 0, run.result()
        assert (folder / f'single{i}.png').read_bytes() == (folder / f'out/s{i}.png').read_bytes(), i
    for i in (1, 2):  # the same columns as on the CPU, the others black
        (folder / f'out/s{i}.png').unlink()
    square = ['128' if x in ('18', '32') else x for x in command]
    code, lines, errors = prisma(*square, '--crop-916')
    assert lines[-1]['rendered'] == 2, (lines, errors)
    rows = pixels((folder / 'out/s2.png').read_bytes(), 128)
    lit = [x for x in range(128) if any(any(row[3*x:3*x + 3]) for row in rows)]
    # 9:16 is 28 to 99; of the margin of 20 on each side, the denoiser leaves only a part
    assert set(range(28, 100)) <= set(lit) <= set(range(8, 121)), lit
    _, lines, _ = prisma(*command)
    assert (lines[-1]['rendered'], lines[-1]['kept'], lines[-1]['failed']) == (0, 3, 1), lines


def grid(path, n, lo, cell, value, forward=None):
    """A smoke file: `value(x, y, z)` gives r g b and the density per metre of a cell. Metres."""
    lit = forward is not None
    cells = [value(x, y, z) for z in range(n[2]) for y in range(n[1]) for x in range(n[0])]
    path.write_bytes((b'SMK2' if lit else b'SMK1') + struct.pack('<3i4f', *n, *lo, cell) + (struct.pack('<f', forward) if lit else b'')
                     + b''.join(struct.pack('<4f', *c) for c in cells))


def test_smoke(folder):
    """Ready-lit smoke is the CPU's. Smoke that the renderer lights, in an even block, is its haze."""
    n, lo, cell = (41, 45, 39), (-.1225, -.071, -.0973), .005  # the block that haze fills around this scene
    grid(folder / 'ready.smk', n, lo, cell, lambda x, y, z: (.9, .3, .1, 4*(x % 9) + y*.3))
    grid(folder / 'lit.smk', n, lo, cell, lambda x, y, z: (.9, .8, .7, 6), .4)
    look = dict(bounces=6, denoise=False, blue_noise=True)
    (folder / 'plain.json').write_text(json.dumps(look))
    (folder / 'haze.json').write_text(json.dumps(dict(look, haze=dict(density=6, forward=.4, color=[.9, .8, .7]))))
    (folder / 'smoke.json').write_text(json.dumps(dict(photo=look, frames=[
        dict(scene='s0.json', out=f'smoke/{k}.png', **({'smoke': f'{k}.smk'} if k != 'none' else {})) for k in ('ready', 'lit', 'none')])))
    size = ['--width', '32', '--height', '32', '--spp', '64']

    def single(name, photo, **env):
        run = prisma('render', str(folder / 's0.json'), '--photo', str(folder / photo), *size, '--out', str(folder / name), **env)
        assert run[0] == 0, run

    def picture(name):
        return [x for row in pixels((folder / name).read_bytes(), 32) for x in row]

    def apart(a, b):
        return (sum((x - y)**2 for x, y in zip(picture(a), picture(b)))/(32*32*3))**.5

    with ThreadPoolExecutor(3) as pool:
        runs = [pool.submit(single, 'cpu.png', 'plain.json', PRISMA_SMOKE=str(folder / 'ready.smk')),
                pool.submit(single, 'haze.png', 'haze.json')]
        code, lines, errors = prisma('batch', str(folder / 'smoke.json'), *size, '--workers', '2', '--allow-software')
        [r.result() for r in runs]
    assert code == 0, (lines, errors)
    ready, lit, haze = apart('cpu.png', 'smoke/ready.png'), apart('haze.png', 'smoke/lit.png'), apart('haze.png', 'smoke/none.png')
    mean = [sum(picture(k))/(32*32*3) for k in ('haze.png', 'smoke/lit.png', 'smoke/none.png')]
    print('smoke: ready-lit RMS', round(ready, 3), 'lit RMS', round(lit, 2), 'without', round(haze, 2), 'means', [round(x, 2) for x in mean])
    assert ready < .5 and apart('smoke/ready.png', 'smoke/none.png') > 10
    assert lit < haze/4 and abs(mean[0] - mean[1]) < 1, (lit, haze, mean)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--allow-software', action='store_true')
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        folder = Path(tmp)
        write(folder)
        test_plan(folder)
        test_streams()
        if args.allow_software:
            test_pictures(folder)
            test_smoke(folder)
    print('PASS: batch list, streams' + (', pictures equal to single renders, continuing' if args.allow_software else ''))
