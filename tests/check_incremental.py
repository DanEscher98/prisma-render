"""Kept films: a frame rendered again traces only what a changed mover reaches.

A closed room with a ceiling lamp, a box that moves and a glowing ball that
moves, written here. Linear EXR output, so equal means equal. Stdlib only.
"""

import array
import json
import math
import os
import random
import shutil
import struct
import subprocess
import tempfile
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "prisma"
WIDTH, SPP = 72, 16
RECIPE = {"gain": 0, "bounces": 4, "blue_noise": True, "floor_radius": 0}
VIEW = {"eye": [0, 1500, 2700], "target": [0, 1000, -1500], "fov": 60}
WHITE, LAMP, RED, GLOW = range(4)


def box(lo, hi, inside=False):
    """Triangles of a box, facing out or, for a room, in."""
    out = []
    for axis in range(3):
        for side in (0, 1):
            u, v = (axis + 1) % 3, (axis + 2) % 3
            corner = []
            for a, b in ((0, 0), (1, 0), (1, 1), (0, 1)):
                p = [0, 0, 0]
                p[axis] = (lo, hi)[side][axis]
                p[u], p[v] = (lo, hi)[a][u], (lo, hi)[b][v]
                corner.append(p)
            if (side == 0) != inside:
                corner.reverse()
            out += [corner[0], corner[1], corner[2], corner[0], corner[2], corner[3]]
    return out


def ball(center, radius, n=8):
    def at(i, j):
        a, b = math.pi * i / n, 2 * math.pi * j / (2 * n)
        return [center[0] + radius * math.sin(a) * math.cos(b), center[1] + radius * math.cos(a),
                center[2] + radius * math.sin(a) * math.sin(b)]

    out = []
    for i in range(n):
        for j in range(2 * n):
            a, b, c, d = at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)
            out += ([a, c, b] if i < n - 1 else []) + ([a, d, c] if i else [])
    return out


# A hall much larger than what moves in it, or every pixel's bounced light would
# meet the movers. A wall closes it off at z = -5: nothing behind can be seen.
ROOM = [
    ("room", None, WHITE, box((-5, 0, -9), (5, 4, 4), inside=True)),
    ("wall", None, WHITE, box((-5, 0, -5.2), (5, 4, -5))),
    ("lamp", None, LAMP, box((-1, 3.9, -1.5), (1, 3.95, 0.5))),
]


def crate(x=-0.8, y=0, z=-0.6, name="crate", mark="crate"):
    return name, mark, RED, box((x, y, z), (x + 0.3, y + 0.4, z + 0.3))


def firefly(x=0.9, y=0.9, z=-0.6, mark="firefly"):
    return "firefly", mark, GLOW, ball((x, y, z), 0.08)


def write(folder, name, parts, view=VIEW, lamp=(12, None), glow=(6, None)):
    """A model and its document. Returns the document's path.

    lamp, glow: strength of the two lights now, and the one to trace them with.
    """
    folder.mkdir(exist_ok=True)
    data, views, accessors, meshes, nodes = b"", [], [], [], []
    for title, mark, material, points in parts:
        flat = array.array("f", (x for p in points for x in p))
        views.append({"buffer": 0, "byteOffset": len(data), "byteLength": 4 * len(flat)})
        accessors.append({
            "bufferView": len(views) - 1, "componentType": 5126, "count": len(points),
            "type": "VEC3", "min": [min(flat[k::3]) for k in range(3)],
            "max": [max(flat[k::3]) for k in range(3)],
        })
        data += flat.tobytes()
        meshes.append({"primitives": [{"attributes": {"POSITION": len(accessors) - 1},
                                       "material": material}]})
        node = {"mesh": len(meshes) - 1, "name": title}
        if mark:
            node["extras"] = {"prisma_mover": mark}
        nodes.append(node)

    def paint(color, light=None, full=None):
        look = {"pbrMetallicRoughness": {"baseColorFactor": [*color, 1], "metallicFactor": 0,
                                         "roughnessFactor": 0.9}, "doubleSided": True}
        if light is not None:
            look["emissiveFactor"] = [1, 1, 1]
            look["extensions"] = {"KHR_materials_emissive_strength": {"emissiveStrength": light}}
        if full:
            look["extras"] = {"prisma_light": [full] * 3}
        return look

    (folder / f"{name}.bin").write_bytes(data)
    (folder / f"{name}.gltf").write_text(json.dumps({
        "asset": {"version": "2.0"}, "scenes": [{"nodes": list(range(len(nodes)))}],
        "nodes": nodes, "meshes": meshes, "accessors": accessors, "bufferViews": views,
        "buffers": [{"uri": f"{name}.bin", "byteLength": len(data)}],
        "materials": [paint((0.7, 0.7, 0.7)), paint((0, 0, 0), *lamp), paint((0.7, 0.2, 0.1)),
                      paint((0, 0, 0), *glow)],
    }))
    document = folder / f"{name}.json"
    document.write_text(json.dumps({"version": 1, "import": f"{name}.gltf", "camera": view}))
    return document


def linear(path):
    """[(r, g, b)] of an uncompressed scanline EXR.

    A 9:16 build leaves columns without samples, which are NaN: read them as 0.
    """
    data = path.read_bytes()
    at = data.index(b"screenWindowWidth\0float\0") + 24 + 4 + 4 + 1
    w, h = (n + 1 for n in struct.unpack_from("<2i", data, data.index(b"dataWindow\0box2i\0") + 17 + 4 + 8))
    at += 8 * h
    pixels = []
    for _ in range(h):
        row = array.array("f")
        row.frombytes(data[at + 8 : at + 8 + 12 * w])
        row = [x if x == x else 0.0 for x in row]
        pixels += zip(row[2 * w :], row[w : 2 * w], row[:w])
        at += 8 + 12 * w
    return pixels


def grey(path):
    """First channel of a PNG without row filters, as the exporter writes it."""
    data, at, packed = path.read_bytes(), 8, b""
    while at < len(data):
        n, kind = struct.unpack_from(">I4s", data, at)
        if kind == b"IDAT":
            packed += data[at + 8 : at + 8 + n]
        at += n + 12
    raw = zlib.decompress(packed)
    w, h = struct.unpack_from(">2I", data, 16)
    return [raw[y * (3 * w + 1) + 1 + 3 * x] for y in range(h) for x in range(w)]


class Bench:
    def __init__(self, folder):
        self.folder, self.n = Path(folder), 0

    def render(self, document, film=None, name=None, width=WIDTH, spp=SPP, cli=CLI, smoke=None,
               kind="exr", height=None, **recipe):
        """(film report, picture path, mask, seconds)"""
        self.n += 1
        out = self.folder / f"out{self.n}" / f"{name or document.stem}.{kind}"
        out.parent.mkdir()
        photo = out.parent / "photo.json"
        photo.write_text(json.dumps({**RECIPE, **recipe}))
        args = [cli, "render", document, "--photo", photo, "--out", out, "--width", str(width),
                "--spp", str(spp), "--workers", "2"]
        if height:
            args += ["--height", str(height)]
        if film:
            args += ["--film", film, "--film-mask", out.parent / "mask.png"]
        env = {k: v for k, v in os.environ.items() if k != "PRISMA_SMOKE"}
        if smoke:
            env["PRISMA_SMOKE"] = str(smoke)
        start = time.perf_counter()
        run = subprocess.run(args, capture_output=True, text=True, env=env, timeout=300)
        seconds = time.perf_counter() - start
        assert run.returncode == 0, run.stdout[-800:] + run.stderr[-800:]
        report = json.loads(run.stdout.splitlines()[-1]).get("film")
        assert (report is not None) == bool(film)
        return report, out, grey(out.parent / "mask.png") if film else None, seconds


def compare(name, got, full, mask, patch=0.03, bias=0.004, width=None):
    """Traced pixels are the full render's. Reused ones may miss only a trace.

    A later sample can find a mover the pilot did not, so single reused pixels
    differ like noise does. Light that is missing would show as a patch: `patch`
    bounds the mean of any 8 x 8 pixels and `bias` that of the whole picture.
    """
    got, full = linear(got), linear(full)
    w = width or int(len(full) ** 0.5)
    differ, blocks = 0, {}
    for i, (a, b, traced) in enumerate(zip(got, full, mask)):
        block = blocks.setdefault((i % w // 8, i // w // 8), [0, 0])
        block[0] += sum(a)
        block[1] += sum(b)
        if a != b:
            assert not traced, f"{name}: a traced pixel is not the full render's"
            differ += 1
    ours, theirs = (sum(block[k] for block in blocks.values()) for k in (0, 1))
    worst = max(abs(a - b) / max(b, 0.1 * theirs / len(blocks)) for a, b in blocks.values())
    error = abs(ours / theirs - 1)
    print(f"  {name}: {sum(map(bool, mask)) / len(full):.1%} traced, {differ / len(full):.1%} "
          f"differ, worst patch {worst:.2%}, mean {error:.3%}", flush=True)
    assert worst <= patch and error <= bias, (worst, error)


def check_reuse(bench):
    home = bench.folder / "a"
    films = home / "film"
    start = write(home, "f0000", [*ROOM, crate(), firefly()])
    plain = bench.render(start)[1].read_bytes()
    first, out, mask, _ = bench.render(start, films)
    assert out.read_bytes() == plain, "keeping a film changed the picture"
    assert first["base"] is None and first["saved"] and first["reused"] == 0 and all(mask)
    assert "note" not in first, first
    assert [p.name for p in films.iterdir()] == ["f0000.film"]

    # Built again somewhere else, with other time stamps: the same content.
    again = write(bench.folder / "b", "f0000", [*ROOM, crate(), firefly()])
    same, out, mask, seconds = bench.render(again, films)
    assert same["base"] == "f0000" and same["traced"] == 0 and not any(mask), same
    assert out.read_bytes() == plain and seconds < 2, seconds

    kept = bench.folder / "kept"
    shutil.copytree(films, kept)

    def change(name, parts, changed, **recipe):
        films = bench.folder / ("film-" + name.replace(" ", "-"))
        shutil.copytree(kept, films)
        scene = write(bench.folder / name.replace(" ", "-"), "f0000", parts)
        report, out, mask, _ = bench.render(scene, films, **recipe)
        assert report["base"] == "f0000" and report["changed"] == changed, report
        full = bench.render(scene)[1]
        compare(name, out, full, mask)
        # What was kept now serves the changed scene, traced and reused alike.
        repeat, twice, _, _ = bench.render(scene, films, **recipe)
        assert repeat["traced"] == 0 and twice.read_bytes() == out.read_bytes()
        return report, mask, films, out.read_bytes() == full.read_bytes()

    exact = dict(reuse_tolerance=0)
    report, mask, films, _ = change("crate moves", [*ROOM, crate(-0.5), firefly()], ["crate"])
    assert 0 < report["traced"] < 0.7 * WIDTH * WIDTH, report
    for x in (-0.65, -0.35):  # the middle of its old front, and of its new one
        depth, scale = 2.7 + 0.3, math.tan(math.radians(30))
        tilt = math.atan2(0.5, 4.2)
        down = math.atan2(1.5 - 0.2, depth) - tilt
        column = WIDTH * (0.5 + 0.5 * x / (depth * scale))
        row = WIDTH * (0.5 + 0.5 * math.tan(down) / scale)
        assert mask[int(row) * WIDTH + int(column)], ("the crate's outline is not traced", x)
    # An exact render does not build on what a tolerance has left over.
    scene = bench.folder / "crate-moves/f0000.json"
    report = bench.render(scene, films, **exact)[0]
    assert report["base"] is None and "tolerance" in report["note"], report
    change("crate moves exactly", [*ROOM, crate(-0.5), firefly()], ["crate"], **exact)
    change("crate gone", [*ROOM, firefly()], ["crate"])
    report, *_, equal = change("crate gone exactly", [*ROOM, firefly()], ["crate"], **exact)
    assert equal and report["pilot"] == 0 and report["reused"], report
    change("firefly moves", [*ROOM, crate(), firefly(0.7)], ["firefly"])
    change("mover added", [*ROOM, crate(), firefly(), crate(0.2, name="other", mark="other")],
           ["other"])
    print("PASS reuse: first render, unchanged, moved, removed, added, glowing")


def check_hidden(bench):
    """Behind the wall, no path reaches. Two movers: only the changed one costs."""
    home, films = bench.folder / "hidden", bench.folder / "hidden/film"
    behind = dict(z=-7, name="hidden", mark="hidden")
    bench.render(write(home, "f0000", [*ROOM, crate(), crate(**behind)]), films)
    scene = write(home, "f0000", [*ROOM, crate(), crate(0.5, **behind)])
    report, out, _, _ = bench.render(scene, films)
    assert report["changed"] == ["hidden"] and report["traced"] == 0, report
    assert out.read_bytes() == bench.render(scene)[1].read_bytes()
    # Seventy movers do not fit in 63 bits. Sharing them traces more, never less.
    crowd = [crate(-1.9 + 0.05 * i, z=-7, name=f"n{i}", mark=f"n{i}") for i in range(70)]
    bench.render(write(home, "f0001", [*ROOM, *crowd, crate()]), films)
    scene = write(home, "f0001", [*ROOM, *crowd[1:], crate()])
    report, out, mask, _ = bench.render(scene, films)
    assert report["changed"] == ["n0"], report
    compare("70 movers", out, bench.render(scene)[1], mask)
    print("PASS hidden mover: nothing traced; more movers than bits")


def check_key(bench):
    home, films = bench.folder / "key", bench.folder / "key/film"
    parts = [*ROOM, crate()]
    bench.render(write(home, "f0000", parts), films)
    kept = (films / "f0000.film").read_bytes()

    def refused(what, document, note=None, **options):
        folder = bench.folder / "key-film"
        shutil.rmtree(folder, ignore_errors=True)
        folder.mkdir()
        (folder / "f0000.film").write_bytes(options.pop("film", kept))
        report, out, mask, _ = bench.render(document, folder, **options)
        assert report["base"] is None and report["reused"] == 0, (what, report)
        assert note is None or note in report["note"], (what, report)
        assert out.read_bytes() == bench.render(document, **options)[1].read_bytes(), what
        assert report["saved"], what

    scene = write(home, "f0000", parts)
    nudged = {**VIEW, "eye": [1, 1500, 2700]}
    refused("camera", write(bench.folder / "key-camera", "f0000", parts, nudged))
    room = [*ROOM[0][3]]
    room[0] = [room[0][0] - 0.001, *room[0][1:]]
    refused("set", write(bench.folder / "key-set", "f0000",
                         [("room", None, WHITE, room), *ROOM[1:], crate()]))
    refused("width", scene, width=WIDTH - 8)
    refused("samples", scene, spp=SPP // 2)
    refused("recipe", scene, bounces=3)
    engine = bench.folder / "engine"
    shutil.copytree(ROOT / "studio", engine / "studio", ignore=shutil.ignore_patterns("__pycache__"))
    (engine / "build").mkdir()
    shutil.copy2(ROOT / "build/studio", engine / "build/studio")
    with (engine / "build/studio").open("ab") as binary:
        binary.write(b"\0")  # another binary that renders the same
    shutil.copy2(CLI, engine / "prisma")
    refused("engine", scene, cli=engine / "prisma")
    refused("short film", scene, film=kept[:-5], note="cut short")
    refused("no film", scene, film=b"")
    refused("old version", scene, film=kept.replace(b"FILM 4", b"FILM 3", 1), note="version")
    print("PASS key: camera, set, width, samples, recipe, engine and damaged films")


def check_camera_still(bench):
    """One film serves a whole shot when the camera stands still."""
    home, films = bench.folder / "shot", bench.folder / "shot/film"
    shot = [write(home, f"f{i:04d}", [*ROOM, crate(-0.9 + 0.2 * i)]) for i in range(4)]
    for i, scene in enumerate(shot):
        report, out, mask, _ = bench.render(scene, films)
        assert report["base"] == (f"f{i - 1:04d}" if i else None), report
        if i:
            compare(f"frame {i}", out, bench.render(scene)[1], mask)
    # An option the films do not support renders in full and says so.
    report, out, _, _ = bench.render(shot[0], films, noise=0.05)
    assert report["base"] is None and not report["saved"] and "noise" in report["note"], report
    # The denoiser and tone curve run on the whole frame, reused or not.
    looks = dict(denoise=True, detail=True, alpha=True, kind="png")
    first = bench.render(shot[0], films, **looks)
    second = bench.render(shot[0], films, **looks)
    assert second[0]["traced"] == 0 and first[1].read_bytes() == second[1].read_bytes()
    assert first[1].read_bytes() == bench.render(shot[0], **looks)[1].read_bytes()
    print("PASS fixed camera, unsupported options, denoiser and alpha")


def check_lights(bench):
    """Sampling the movers' lights apart changes the noise, not the light."""
    home = bench.folder / "lights"
    marked = write(home, "marked", [*ROOM, crate(), firefly()])
    plain = write(home, "plain", [*ROOM, crate(mark=None), firefly(mark=None)])
    means = []
    for scene in (marked, plain):
        total = [0, 0, 0]
        for seed in range(1, 5):  # 4 x 256 samples
            for pixel in linear(bench.render(scene, width=32, spp=256, seed=seed)[1]):
                total = [a + b for a, b in zip(total, pixel)]
        means.append(total)
    error = max(abs(a / b - 1) for a, b in zip(*means))
    assert error < 0.01, means
    print(f"PASS lights sampled apart: mean differs by {error:.3%} at 1024 samples")


def check_dimmers(bench):
    """A light at another strength is arithmetic: nothing is traced."""
    home, films = bench.folder / "dim", bench.folder / "dim/film"

    def scene(name, lamp, glow, x=-0.8, marked=True):
        return write(home, name, [*ROOM, crate(x), firefly(mark=None)],
                     lamp=(lamp, marked and 12), glow=(glow, marked and 6))

    base = linear(bench.render(scene("f0000", 12, 6), films)[1])
    unkept = [bench.render(scene("plain", 12, 6, marked=m))[1].read_bytes() for m in (True, False)]
    assert unkept[0] == unkept[1], "without a film the marks change the picture"

    def both(lamp, glow):
        report, out, _, _ = bench.render(scene("f0000", lamp, glow), films)
        assert report["traced"] == 0 and report["base"] == "f0000", report
        return linear(out)

    # Light adds up: each alone, and both at half, from one film.
    first, second, half = both(12, 0), both(0, 6), both(6, 3)
    for a, b, c, d in zip(base, first, second, half):
        for k in range(3):
            assert abs(a[k] - b[k] - c[k]) < 1e-3 * a[k] + 1e-5, (a, b, c)
            assert abs(a[k] / 2 - d[k]) < 1e-3 * a[k] + 1e-5, (a, d)
    # And it is the light a render at those strengths finds.
    films, means = home / "long", []
    many = dict(width=32, spp=256)
    bench.render(scene("f0000", 12, 6), films, **many)
    for case in (scene("f0000", 3, 9), scene("other", 3, 9, marked=False)):
        report, out, _, _ = bench.render(case, films if case.stem == "f0000" else None, **many)
        assert not report or report["traced"] == 0, report
        means.append([sum(p[k] for p in linear(out)) for k in range(3)])
    error = max(abs(a / b - 1) for a, b in zip(*means))
    assert error < 0.02, means
    # A dimmed light and a mover at once: only the mover costs.
    films = bench.folder / "dim/film"
    report, out, mask, _ = bench.render(scene("f0000", 4, 6, x=-0.7), films)
    assert report["changed"] == ["crate"] and report["reused"], report
    compare("dimmed, box moved", out,
            bench.render(scene("f0000", 4, 6, x=-0.7), home / "fresh")[1], mask)
    # Exposure and display curve act on finished sums, whatever they were before.
    look = dict(ev=1.5, tonemap="agx", glare=0.1, kind="png")
    case = scene("f0000", 12, 6, x=-0.7)
    report, out, _, _ = bench.render(case, home / "fresh", **look)
    assert report["traced"] == 0, report
    assert out.read_bytes() == bench.render(case, home / "look", **look)[1].read_bytes()
    print(f"PASS dimmers: mean light differs by {error:.3%} from a render at that strength")


def smoke(path, x):
    """A small cloud in one corner of the room."""
    n, cell = 8, 0.08
    body = struct.pack("<4s3i4f", b"SMK1", n, n, n, x, 0.1, -1.0, cell)
    path.write_bytes(body + struct.pack("<4f", 0.3, 0.3, 0.35, 6) * n**3)
    return path


def check_smoke(bench):
    home, films = bench.folder / "smoke", bench.folder / "smoke/film"
    home.mkdir()
    scene = write(home, "f0000", [*ROOM, crate()])
    bench.render(scene, films, smoke=smoke(home / "a.smk", 0.7))
    moved = smoke(home / "b.smk", 0.9)
    report, out, mask, _ = bench.render(scene, films, smoke=moved)
    assert report["changed"] == ["PRISMA_SMOKE"] and report["reused"], report
    compare("smoke moves", out, bench.render(scene, smoke=moved)[1], mask)
    films = home / "exact"
    bench.render(scene, films, smoke=moved)
    report, out, mask, _ = bench.render(scene, films, reuse_tolerance=0)
    assert report["changed"] == ["PRISMA_SMOKE"] and report["pilot"] == 0, report
    assert out.read_bytes() == bench.render(scene)[1].read_bytes(), "smoke gone: not the plain room"
    print("PASS smoke as a mover")


def wire(x, material=RED):
    return "wire", "wire", material, box((x, 0.02, -0.6), (x + 0.002, 3.5, -0.598))


def check_thin(bench):
    """A wire that few of a pixel's samples meet leaves no ghost and no gap."""
    home, size = bench.folder / "thin", dict(width=144)

    def shows(x):  # the same samples with the wire alone, glowing
        return [sum(p) > 0 for p in linear(bench.render(write(home, "g", [wire(x, GLOW)]), **size)[1])]

    old, new = shows(-0.8), shows(0.3)
    for name, parts, seen in (("moved", [*ROOM, wire(0.3)], [a or b for a, b in zip(old, new)]),
                              ("gone", ROOM, old)):
        films = home / name
        bench.render(write(home, "f0000", [*ROOM, wire(-0.8)]), films, **size)
        scene = write(home, "f0000", parts)
        report, out, mask, _ = bench.render(scene, films, **size)
        full = linear(bench.render(scene, **size)[1])
        wrong = sum(s and a != b for s, a, b in zip(seen, linear(out), full))
        assert sum(seen) > 50 and not wrong, (name, wrong, sum(seen))
        assert report["traced"] < 0.1 * 144 * 144, report
        print(f"  wire {name}: {sum(seen)} pixels show it, all as in a full render")
    print("PASS thin movers")


def check_faint(bench):
    """What a strong light hid when a box moved must not show once it is off."""
    home, films, many = bench.folder / "faint", bench.folder / "faint/film", dict(spp=64)

    def scene(lamp, glow, x):
        crate = "crate", "crate", RED, box((x, 0, -0.9), (x + 0.5, 0.9, -0.4))
        return write(home, "f0000", [*ROOM, crate, firefly(2.2, 0.5, mark=None)],
                     lamp=(lamp, 12), glow=(glow, 0.3))

    bench.render(scene(12, 0.3, -0.8), films, **many)
    assert bench.render(scene(12, 0.3, -1.6), films, **many)[0]["changed"] == ["crate"]
    night = scene(0, 120, -1.6)
    report, out, mask, _ = bench.render(night, films, **many)
    assert report["traced"] == 0, report
    compare("strong light off, faint one up", out,
            bench.render(night, home / "fresh", **many)[1], [0] * len(mask), patch=0.06)
    # Brighter than a sample may be: dimmed, it is as bright as it should be.
    films = home / "bright"
    bench.render(write(home, "f0001", ROOM, lamp=(40, 40)), films, **many)
    report, out, mask, _ = bench.render(write(home, "f0001", ROOM, lamp=(4, 40)), films, **many)
    assert report["traced"] == 0, report
    compare("bright lamp at a tenth", out,
            bench.render(write(home, "plain", ROOM, lamp=(4, None)), **many)[1], mask)
    # Lights keep their films when the file lists its materials in another order.
    films, parts = home / "order", [*ROOM, firefly(mark=None)]
    bench.render(write(home, "f0002", parts, lamp=(12, 12), glow=(6, 6)), films)
    scene = write(home, "f0002", parts, lamp=(0, 12), glow=(6, 6))
    want = linear(bench.render(scene, home / "order-fresh")[1])
    path = scene.with_suffix(".gltf")
    data = json.loads(path.read_text())
    looks = data["materials"]
    looks[LAMP], looks[GLOW] = looks[GLOW], looks[LAMP]
    for mesh in data["meshes"]:
        for part in mesh["primitives"]:
            part["material"] = {LAMP: GLOW, GLOW: LAMP}.get(part["material"], part["material"])
    path.write_text(json.dumps(data))
    got = linear(bench.render(scene, films)[1])
    a, b = (sum(map(sum, picture)) for picture in (got, want))
    assert abs(a / b - 1) < 0.01, ("another lamp was turned off", a, b)
    print("PASS faint and bright lights, lights in another order")


def check_files(bench):
    """Damaged films, a folder that cannot be written, killed and rival engines."""
    home, films = bench.folder / "files", bench.folder / "files/film"
    scene = write(home, "f0000", [*ROOM, crate()], lamp=(12, 12))
    plain = bench.render(scene, films)[1].read_bytes()
    film = films / "f0000.film"
    good = film.read_bytes()
    body = good.index(b"\n") + 1
    for at in (body, (body + len(good)) // 2, len(good) - 12, len(good) - 1):
        film.write_bytes(good[:at] + bytes([good[at] ^ 64]) + good[at + 1 :])
        report, out, _, _ = bench.render(scene, films)
        assert report["base"] is None and "damaged" in report["note"], (at, report)
        assert out.read_bytes() == plain and film.read_bytes() == good, at
    old, young = films / "f0009.film.1.part", films / "f0008.film.1.part"
    old.write_bytes(b"x")
    young.write_bytes(b"x")
    os.utime(old, (1, 1))
    bench.render(scene, films)
    assert young.exists() and not old.exists() and film.exists()
    if os.geteuid():
        films.chmod(0o555)
        try:
            moved = write(home, "f0000", [*ROOM, crate(0)], lamp=(12, 12))
            report, out, _, _ = bench.render(moved, films)
        finally:
            films.chmod(0o755)
        assert not report["saved"] and "cannot write" in report["note"] and out.exists(), report
        assert film.read_bytes() == good
    photo = home / "photo.json"
    photo.write_text(json.dumps(RECIPE))
    runs = []
    for k in range(5):
        (home / str(k)).mkdir()
        runs.append(subprocess.Popen(
            [CLI, "render", scene, "--photo", photo, "--out", home / str(k) / "f.png", "--width",
             "72", "--spp", "16", "--workers", "1", "--film", home / "race"],
            stdout=subprocess.PIPE))
    for run in runs:
        assert json.loads(run.communicate(timeout=120)[0].splitlines()[-1])["ok"]
    assert len({(home / str(k) / "f.png").read_bytes() for k in range(5)}) == 1
    assert [p.name for p in (home / "race").iterdir()] == ["f.film"]
    print("PASS films: damaged, left over, not writable, five engines at once")


def check_shape(bench):
    """Rectangles, a sample limit of one's own, and light aimed by the whole scene."""
    home = bench.folder / "shape"
    for width, height in ((96, 54), (54, 96)):
        films, size = home / f"{width}", dict(width=width, height=height)
        bench.render(write(home, "f0000", [*ROOM, crate(), wire(0.5)], lamp=(12, 12)), films, **size)
        scene = write(home, "f0000", [*ROOM, crate(-0.5), wire(0.2)], lamp=(12, 12))
        report, out, mask, _ = bench.render(scene, films, **size)
        assert report["changed"] == ["crate", "wire"] and report["reused"], report
        assert report["traced"] + report["reused"] == len(mask) == width * height, report
        compare(f"{width} x {height}", out, bench.render(scene, home / f"fresh{width}", **size)[1],
                mask, width=width)
        # As wide, but of another height: another picture.
        report, *_ = bench.render(scene, films, width=width, height=height + 2)
        assert report["base"] is None and report["saved"], report
    films, scene = home / "clip", lambda now: write(home, "f0001", ROOM, lamp=(now, 6))
    bench.render(scene(6), films, sample_clamp=2)
    report, out, mask, _ = bench.render(scene(1), films, sample_clamp=2)
    assert report["traced"] == 0, report
    compare("own sample limit", out,
            bench.render(write(home, "plain", ROOM, lamp=(1, None)), sample_clamp=2)[1], mask)
    scene = write(home, "f0002", [crate(), firefly(mark=None)])
    path = scene.with_suffix(".gltf")
    data = json.loads(path.read_text())
    data["materials"][RED]["extensions"] = {
        "KHR_materials_transmission": {"transmissionFactor": 1}, "KHR_materials_ior": {"ior": 1.5}}
    path.write_text(json.dumps(data))
    panel = dict(pos=[0, 3000, 0], target=[0, 0, 0], size=[800, 800], radiance=[9, 9, 9])
    for _ in range(2):
        report, out, _, _ = bench.render(scene, home / "aimed", caustics=4096, floor_radius=5000,
                                         lights=[panel])
        assert report["base"] is None and not report["saved"] and "caustics" in report["note"], report
    print("PASS rectangles, own sample limit, caustics refused")


def check_random(bench, seeds=(3, 5)):
    """Changes in random order, all on one film, against renders from nothing."""
    size = 48
    for seed in seeds:
        r, home = random.Random(seed), bench.folder / f"random{seed}"
        now = dict(crate=-0.8, wire=None, fly=None, lamp=1, glow=1, eye=0, first=False)
        recipe, log = dict(ev=0, bounces=4), []
        for step in range(8):
            if step:
                what = r.choice(["crate", "crate", "wire", "fly", "lamp", "glow", "first", "eye",
                                 "ev", "bounces"])
                spot = round(r.uniform(-1.5, 1.5), 2)
                value = {"crate": spot, "wire": r.choice((None, spot)), "fly": r.choice((None, spot)),
                         "lamp": r.choice((0, 0.05, 1, 3)), "glow": r.choice((0, 0.3, 1, 20)),
                         "first": not now["first"], "eye": r.choice((0, 200)),
                         "ev": r.choice((0, 1)), "bounces": r.choice((3, 4))}[what]
                (recipe if what in recipe else now)[what] = value
                log.append(f"{what}={value}")
            movers = [crate(now["crate"])]
            if now["wire"] is not None:
                movers.append(wire(now["wire"]))
            if now["fly"] is not None:
                movers.append(firefly(now["fly"], 1.4, -1))
            still = [*ROOM, firefly(2, 0.7, -0.8, mark=None)]
            scene = write(home, "f0000", movers + still if now["first"] else still + movers,
                          {**VIEW, "eye": [now["eye"], 1500, 2700]},
                          lamp=(12 * now["lamp"], 12), glow=(6 * now["glow"], 6))
            options = dict(width=size, spp=32, **recipe)
            _, out, mask, _ = bench.render(scene, home / "film", **options)
            fresh = bench.render(scene, home / f"fresh{step}", **options)[1]
            # Listed in another order, equal triangles are summed in another order.
            compare(f"seed {seed}, {' '.join(log[-1:]) or 'start'}", out, fresh, mask, patch=0.06,
                    bias=0.01)
    print("PASS random changes")


def check_time(bench):
    home, films = bench.folder / "time", bench.folder / "time/film"
    size = dict(width=360, spp=32)
    bench.render(write(home, "f0000", [*ROOM, crate()]), films, **size)
    scene = write(home, "f0000", [*ROOM, crate(-0.75)])
    report, out, mask, quick = bench.render(scene, films, **size)
    _, full, _, slow = bench.render(scene, **size)
    compare("360 px", out, full, mask)
    print(f"  full {slow:.1f} s, incremental {quick:.1f} s: {slow / quick:.1f}x")
    return slow / quick


CASES = [check_reuse, check_hidden, check_key, check_camera_still, check_lights,
         check_dimmers, check_smoke, check_thin, check_faint, check_files, check_shape,
         check_random]

if __name__ == "__main__":
    import sys

    chosen = [case for case in [*CASES, check_time] if case.__name__[6:] in sys.argv[1:]]
    for case in chosen or [*CASES, check_time]:
        with tempfile.TemporaryDirectory() as tmp:
            ratio = case(Bench(tmp))
        if case is check_time:
            assert ratio >= 2, f"only {ratio:.1f}x faster"
            print("PASS time")
