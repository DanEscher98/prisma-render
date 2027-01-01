"""prisma batch: the list, what is kept, and that one bad scene does not stop the rest. No GPU needed.

With --allow-software it also draws on an emulated adapter and compares with single renders, byte for byte.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch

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
        def __init__(self, *_):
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


def prisma(*args):
    run = subprocess.run([ROOT / 'prisma', *args], capture_output=True, text=True)
    return run.returncode, [json.loads(line) for line in run.stdout.splitlines()], run.stderr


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
    _, lines, _ = prisma(*command)
    assert (lines[-1]['rendered'], lines[-1]['kept'], lines[-1]['failed']) == (0, 3, 1), lines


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
    print('PASS: batch list, streams' + (', pictures equal to single renders, continuing' if args.allow_software else ''))
