"""Bodies that only cast shadows, and a camera with roll and shift. Stdlib only.

--gpu also compares the GPU with the CPU (Node, webgpu and an adapter; --allow-software for an emulated one).
"""
import argparse
import json
import math
import sys
from pathlib import Path
from subprocess import PIPE, Popen
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "studio"))
sys.path.insert(0, str(ROOT / "tests"))
from animation import CameraPath  # noqa: E402
from cli import Session  # noqa: E402
from model import Model  # noqa: E402
from vision import coverage  # noqa: E402
from check_batch import pixels  # noqa: E402
import check_incremental as kept  # noqa: E402

SIDE = 64
PHOTO = dict(blue_noise=True, bounces=4, floor=[.6, .6, .6], lights=[
    dict(pos=[-250, 400, 200], target=[0, 0, 0], size=[60, 60], radiance=[40, 40, 40])], gain=.2)


def matte(*color):
    return dict(color=list(color), metal=0, rough=.9)


# A red post before a blue wall, a mirror beside it and a green knob that tells the sides apart.
SCENE = dict(
    version=1, camera=dict(eye=[0, 90, 420], target=[0, 60, 0], fov=36),
    materials=dict(post=matte(.8, .02, .02), wall=matte(.05, .1, .7), knob=matte(.05, .7, .05),
                   mirror=dict(color=[.95, .95, .95], metal=1, rough=.02)),
    parts=dict(
        post=dict(shape="box", size=[36, 90, 36], material="post", pos=[0, 45, 40]),
        wall=dict(shape="box", size=[220, 150, 6], material="wall", pos=[0, 75, -80]),
        knob=dict(shape="sphere", radius=12, material="knob", pos=[70, 100, 0]),
        mirror=dict(shape="box", size=[4, 90, 90], material="mirror", pos=[-75, 45, 10], rot=[0, -55, 0])))


def scene(drop=(), **camera):
    return dict(SCENE, camera=dict(SCENE["camera"], **camera),
                parts={k: v for k, v in SCENE["parts"].items() if k not in drop})


class Bench:
    def __init__(self, session, folder, software):
        self.session, self.folder, self.software, self.count = session, folder, software, 0

    def picture(self, doc, photo=None, width=SIDE, height=SIDE, spp=16, **options):
        self.session.update(doc)
        self.count += 1
        path = self.folder / f"{self.count}.ppm"
        self.session.action({"render": dict(out=str(path), width=width, height=height, spp=spp, **options,
                                            **({} if photo is None else dict(photo={**PHOTO, **photo})))})
        raw = path.read_bytes()[-3 * width * height:]
        return list(zip(raw[::3], raw[1::3], raw[2::3]))

    def mask(self, doc, width=SIDE, height=SIDE):
        self.session.update(doc)
        return list(coverage(self.session, width, height=height)[0])


def red(p):
    return p[0] > 60 and p[0] > 2 * max(p[1:])


def share(a, b, within=2):
    return sum(abs(x - y) <= within for p, q in zip(a, b) for x, y in zip(p, q)) / (3 * len(a))


def check_shadow(bench):
    """Where the post itself is not, hiding it changes nothing, to the last bit."""
    hide = dict(shadow_only=["post"])
    seen, hidden = bench.picture(scene(), {}), bench.picture(scene(), hide)
    gone = bench.picture(scene(drop=["post"]), {})
    assert bench.picture(scene(), dict(shadow_only=[])) == seen
    body = [red(p) for p in seen]
    # The post's own reflection is red too, left of column 20.
    inside = [i for i in range(SIDE * SIDE) if body[i] and 24 <= i % SIDE <= 40]
    assert len(inside) > 150, len(inside)
    assert all(hidden[i] == seen[i] for i in range(SIDE * SIDE) if not 20 <= i % SIDE <= 44)
    assert not any(red(hidden[i]) for i in inside), "the hidden post shows"
    mirrored = [i for i in range(SIDE * SIDE) if i % SIDE < 20 and body[i]]
    assert len(mirrored) > 10 and all(red(hidden[i]) for i in mirrored), "the mirror lost the post"
    darker = sum(sum(g) - sum(h) > 30 for g, h in zip(gone, hidden))
    assert darker > 80, darker
    # With alpha only what shows is covered, and a denoiser that knew of the post would leave its outline.
    guide = dict(hide, denoise=True, detail=True)
    smooth, free = bench.picture(scene(), guide, spp=64), bench.picture(scene(), hide, spp=256)
    error = math.sqrt(sum((x - y) ** 2 for i in inside for x, y in zip(smooth[i], free[i])) / (3 * len(inside)))
    assert error < 8, error
    for name in (dict(shadow_only=["nobody"]), dict(shadow_only="post")):
        try:
            bench.picture(scene(), name)
        except ValueError:
            continue
        raise AssertionError("accepted " + str(name))
    print(f"PASS shadow only: unseen, in the mirror, {darker} pixels in its shade, denoised error {error:.1f}")


def check_lens(bench):
    """Roll turns the picture, shift moves it: geometry first, then the same in every renderer."""
    alone = ["wall"]
    base = bench.mask(scene(alone))
    at = lambda m, x, y: m[y * SIDE + x]
    # Clockwise camera, so the picture turns the other way: what was right is now on top.
    turned = bench.mask(scene(alone, roll=90))
    wrong = sum(at(turned, x, y) != at(base, SIDE - 1 - y, x) for x in range(SIDE) for y in range(SIDE))
    assert wrong <= 4, wrong
    assert sum(a != b for a, b in zip(bench.mask(scene(alone, roll=180)), base[::-1])) <= 4
    assert bench.mask(scene(alone, roll=0, shift=[0, 0])) == base
    for dx, dy in ((9, 0), (0, 7), (-5, -11)):
        moved = bench.mask(scene(alone, shift=[dx / SIDE, dy / SIDE]))
        wrong = sum(at(moved, x, y) != at(base, x + dx, y - dy) for x in range(SIDE) for y in range(SIDE)
                    if 0 <= x + dx < SIDE and 0 <= y - dy < SIDE)
        assert wrong <= 4, (dx, dy, wrong)
    # Parts of the height, also in a wide picture.
    wide, moved = (bench.mask(scene(alone, **c), 96, 48) for c in ({}, dict(shift=[10 / 48, 0])))
    assert sum(moved[y * 96 + x] != wide[y * 96 + x + 10] for y in range(48) for x in range(86)) <= 4
    # Fast, Photoreal and its aperture and denoiser agree with that geometry.
    flat = scene(alone)
    for options in (dict(), dict(photo={}), dict(photo=dict(f_stop=8, denoise=True, detail=True))):
        plain, still = (bench.picture(d, **options) for d in (flat, scene(alone, roll=0, shift=[0, 0])))
        assert plain == still
        over = bench.picture(scene(alone, roll=180), spp=64, **options)
        straight = bench.picture(flat, spp=64, **options)
        close = share(over[::-1], straight, 12)
        assert close > .95, (options, close)
    path = CameraPath([dict(time=0, eye=[0, 90, 420], target=[0, 60, 0], fov=36, roll=0),
                       dict(time=1, eye=[9, 90, 420], target=[0, 60, 0], fov=36, roll=10)])
    lens = [0] * 14
    lens[12:] = .2, .1  # a path without a shift keeps the scene's
    path.place(lens, .5)
    assert lens[11] == 5 and lens[12:] == [.2, .1] and lens[9] == 36
    print("PASS camera: roll and shift, in masks, Fast, Photoreal, depth of field and paths")


def check_kept(folder):
    """What a hidden mover shades is traced again when it moves. Where it only stands before the set, nothing is."""
    bench, films = kept.Bench(folder), folder / "film"
    hide = dict(shadow_only=["mat2"])  # the crates
    parts = lambda x: [*kept.ROOM, kept.crate(x), kept.firefly()]
    bench.render(kept.write(folder / "a", "f0000", parts(-.8)), films, **hide)
    moved = kept.write(folder / "b", "f0000", parts(-.5))
    report, out, mask, _ = bench.render(moved, films, **hide)
    assert report["changed"] == ["crate"] and 0 < report["traced"] < .7 * kept.WIDTH ** 2, report
    full = bench.render(moved, **hide)[1]
    kept.compare("hidden crate moves", out, full, mask)
    assert full.read_bytes() != bench.render(moved)[1].read_bytes()
    report = bench.render(moved, films)[0]
    assert report["base"] is None, "a film without the crate served a picture that shows it"
    for turn in (dict(roll=3), dict(shift=[.01, 0])):
        view = kept.write(folder / "c", "f0000", parts(-.5), view={**kept.VIEW, **turn})
        assert bench.render(view, films, **hide)[0]["base"] is None, turn
    print("PASS kept films: a hidden mover, and another camera")


def check_editor():
    """The editor builds cameras of its own, in the same form, and an export keeps the turn of the scene's."""
    sys.path.insert(0, str(ROOT / "editor"))
    from studio_bridge import StudioBridge
    editor = StudioBridge.__new__(StudioBridge)
    view = dict(eye=[0, 90, 420], target=[0, 60, 0], fov=36)

    class Worker:
        model = Model(scene(roll=5, shift=[.1, .2]), 0, None, None)

    editor.session = Worker
    assert editor._render_camera({})[0] == Worker.model.camera
    assert editor._render_camera(view)[0] == Model(scene(), 0, None, None).camera
    print("PASS editor: its cameras have the worker's form")


def check_gpu(bench):
    """Everything at once, against the CPU."""
    software = dict(device="gpu", **(dict(allow_software=True) if bench.software else {}))
    doc = scene(roll=17, shift=[.12, -.08])
    for photo in (dict(), dict(shadow_only=["post"]), dict(shadow_only=["post"], f_stop=5.6, denoise=True, detail=True)):
        cpu, gpu = bench.picture(doc, photo), bench.picture(doc, photo, **software)
        close = share(cpu, gpu)
        assert close > .985, (photo, close)
        print(f"  {' '.join(photo) or 'plain'}: {close:.2%} of values within 2")
    # Half-transparent crates, hidden and not, in one scene: both reasons to look past a surface.
    folder = bench.folder / "glass"
    path = kept.write(folder, "f0000", [*kept.ROOM, kept.crate(), kept.firefly(0, .5, .4)],
                      view={**kept.VIEW, "roll": -8})
    model = json.loads((folder / "f0000.gltf").read_text())
    for look in model["materials"][2:]:
        look["alphaMode"] = "BLEND"
        look["pbrMetallicRoughness"]["baseColorFactor"][3] = .5
    (folder / "f0000.gltf").write_text(json.dumps(model))
    bench.session.folder = folder
    doc = json.loads(path.read_text())
    recipe = dict(kept.RECIPE, lights=[])
    pictures, usual = [], None
    for hidden in ([], ["mat2"], ["mat3"]):
        cpu, gpu = (bench.picture(doc, dict(recipe, shadow_only=hidden), **o) for o in ({}, software))
        # A room lit by what glows in it differs a little more; hiding must add nothing to that.
        close = share(cpu, gpu)
        usual = usual or close
        assert close > .9 and close > usual - .005, (hidden, close, usual)
        assert cpu not in pictures
        pictures.append(cpu)
    # A take that stays on the GPU has a denoiser guide of its own.
    look = dict(PHOTO, denoise=True, detail=True, shadow_only=["post"])
    keys = [dict(time=t, **SCENE["camera"], roll=r, shift=[.1, 0]) for t, r in ((0, 0), (1, 20))]
    takes = []
    for name, more in (("cpu", {}), ("resident", dict(software, resident=True))):
        bench.session.update(scene())
        bench.session.action({"animate": dict(out=str(bench.folder / name), photo=look, start=.5, end=.6, fps=10,
                                              width=SIDE, spp=16, slices=2, camera=keys, **more)})
        takes.append(list(zip(*[iter(x for row in pixels((bench.folder / name / "frame-0000.png").read_bytes(), SIDE)
                                     for x in row)] * 3)))
    close = share(*takes)
    assert close > .985, close
    print(f"  see-through crates, and a take that stays on the GPU: {close:.2%}")
    print("PASS GPU: roll, shift and bodies that only cast shadows, as on the CPU")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gpu", action="store_true")
    parser.add_argument("--allow-software", action="store_true")
    args = parser.parse_args()
    with TemporaryDirectory() as tmp, Popen([ROOT / "build/studio"], stdin=PIPE, stdout=PIPE) as worker:
        bench = Bench(Session(worker), Path(tmp), args.allow_software)
        try:
            if args.gpu:
                check_gpu(bench)
            else:
                check_shadow(bench)
                check_lens(bench)
                check_kept(Path(tmp))
                check_editor()
        finally:
            worker.stdin.close()


if __name__ == "__main__":
    main()
