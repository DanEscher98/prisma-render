"""What a kept film depends on: one key for the set and one hash per mover.

A film holds the sums of a finished frame (see studio/reuse.hpp). It may stand in
for a new render of the same set, seen by the same camera with the same recipe.
Everything is hashed by content, so a rebuilt scene with equal bytes keeps its
films, wherever its files lie and whenever they were written.
"""

import json
import os
import re
from hashlib import blake2b
from pathlib import Path

SMOKE = "PRISMA_SMOKE"  # the smoke grid is a mover of its own, named after its variable
SMOKE_ID = 64
IDS = SMOKE_ID - 1  # movers past this many share bits: still right, only coarser
WIDTHS = (3, 3, 2, 3, 1)  # components of each column of a "buffer" shape
SIZES = {5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4}
MAPS = ("color", "roughness", "normal", "height")


LIGHTS = 8  # dimmers a worker takes; further ones are part of the set
# Recipe options that act on finished sums. A film serves any value of them.
DEVELOP = {"ev", "tonemap", "glare", "denoise", "detail", "oidn"}


def digest(*parts):
    h = blake2b(digest_size=16)
    for part in parts:
        data = part if isinstance(part, bytes) else repr(part).encode()
        h.update(b"%d:" % len(data))
        h.update(data)
    return h.hexdigest()


class Contents:
    """Hashes of files and parts of files, each read once."""

    def __init__(self):
        self.known = {}

    def of(self, path, offset=0, size=None):
        key = os.fspath(path), offset, size
        if key not in self.known:
            h = blake2b(digest_size=16)
            with open(path, "rb") as stream:
                stream.seek(offset)
                left = size
                while left is None or left > 0:
                    part = stream.read(1 << 20 if left is None else min(left, 1 << 20))
                    if not part:
                        break
                    h.update(part)
                    left = None if left is None else left - len(part)
            self.known[key] = h.hexdigest()
        return self.known[key]


def engine(root):
    """The compiled worker and the front end that prepares its input."""
    files = [root / "build/studio", *sorted((root / "studio").glob("*.py"))]
    contents = Contents()
    return digest(*(contents.of(file) for file in files))


def numbers(movers):
    """{name: 1..63} in order of appearance."""
    names = dict.fromkeys(name for name in movers if name is not None)
    return {name: 1 + i % IDS for i, name in enumerate(names)}


def dimmers(model, clip=10):
    """{material: (emission to trace with, gain)} of the lights that may change.

    A light is traced at its reference and gets its strength afterwards, so that
    neither its strength nor its colour is an input of the film. A colour that
    the reference lacks cannot be brought back: such a light belongs to the set.
    The worker clips samples at `clip`: a brighter light is traced turned down.
    """
    found = {}
    for name, look in model.imported.looks.items() if model.imported else ():
        full = look.reference
        own = name in model.data.get("materials", {})
        if full is None or own or name not in model.materials or len(found) == LIGHTS:
            continue
        if any(now > 0 and not top for now, top in zip(look.emission, full)):
            continue
        scale = min(1, clip / max(full))
        full = [x * scale for x in full]
        found[name] = full, [now / top if top else 1 for now, top in zip(look.emission, full)]
    return found


def lights_command(model, found):
    slot = {name: i for i, name in enumerate(model.materials)}
    words = ["lights", len(found)]
    for name, (full, gain) in found.items():
        words += [slot[name], *full, *gain]
    return " ".join(map(repr, words)).replace("'", "")


def shape_hash(text, contents):
    """A shape by what it is. Imported ones name files, offsets and a time stamp."""
    if not text.startswith("buffer "):
        return digest(text)
    words = text.split()
    parts, vertices, triangles = words[:6], int(words[3]), int(words[4])
    at = 6
    for k, width in enumerate(WIDTHS):
        if words[at] == "-":
            parts.append("-")
            at += 1
            continue
        path, offset, stride, kind, unit = words[at : at + 5]
        rows = 3 * triangles if k == 4 else vertices
        size = int(stride) * (rows - 1) + width * SIZES[int(kind)]
        file = os.fsdecode(bytes.fromhex(path))
        parts += [stride, kind, unit, contents.of(file, int(offset), size)]
        at += 5
    return digest(parts)


def identity(root, model, options, view, width, height, spp, lights=()):
    """(key, [(id, name, hash)]) of a render, with `view` its camera and vapor."""
    contents, imported = Contents(), model.imported
    maps = options.get("textures", {})
    pictures = []
    if imported:
        for path, offset, size, _ in imported.images:
            pictures.append(contents.of(os.fsdecode(bytes.fromhex(path)), offset, size))
    materials, shapes, own = {}, {}, model.data.get("materials", {})

    def material(name):
        if name not in materials:
            parts = [list(model.materials[name])]
            if imported and name in imported.looks and name not in own:
                look = imported.looks[name]
                parts += ["dimmer", list(lights).index(name), *lights[name][0]] if name in lights else look.emission
                parts += [look.alpha, look.cutoff, look.opacity, look.bump]
                # By content: an image's number depends on what else the file has.
                parts += [entry and (pictures[entry[0]], *entry[1:]) for entry in look.maps]
            pattern = maps.get(name, {})
            parts.append(sorted(
                (k, contents.of(v) if k in MAPS else v) for k, v in pattern.items()
            ))
            materials[name] = digest(parts)
        return materials[name]

    def shape(text):
        if text not in shapes:
            shapes[text] = shape_hash(text, contents)
        return shapes[text]

    groups = {None: []}
    for node, _, row in model.rows.values():
        place = row.split(" ", 1)[1]  # after the number of the material
        groups[None].append((shape(node.shape), material(node.material), place))
    if imported:
        texts = list(imported.known)
        for (_, i, look, pos, axes), mover in zip(imported.instances, imported.movers):
            groups.setdefault(mover, []).append((shape(texts[i]), material(look), pos, axes))
    recipe = {k: v for k, v in options.items() if k != "textures" and k not in DEVELOP and not k.startswith("reuse_")}
    if "hdri" in recipe:
        recipe["hdri"] = contents.of(recipe["hdri"])
    key = digest(
        engine(root), view, width, height, spp, json.dumps(recipe, sort_keys=True),
        imported.lamps if imported else [], groups.pop(None), [full for full, _ in lights.values()] if lights else [],
    )
    ids = numbers(imported.movers if imported else [])
    movers = [(ids[name], name, digest(parts)) for name, parts in groups.items()]
    smoke = os.environ.get(SMOKE)
    if smoke:
        movers.append((SMOKE_ID, SMOKE, contents.of(smoke)))
    return key, movers


def header(path):
    """(key, {mover: hash}) of a film, or None if it is not one."""
    try:
        with open(path, "rb") as stream:
            words = stream.readline(1 << 24).decode("ascii").split()
        if words[0] != "PRISMA-FILM":
            return None
        listed = words[15:]
        return words[2], dict(zip(listed[1::3], listed[2::3]))
    except (OSError, ValueError, IndexError):
        return None


def choose(folder, own, key, movers):
    """The film to start from: this frame's, or the nearest of the same set.

    The films' own first lines are read instead of an index, so engines that
    render side by side have no shared file to keep in step.
    """
    found = header(own)
    if found and found[0] == key:
        return own
    now = {name.encode().hex(): value for _, name, value in movers}

    def number(path):
        digits = re.findall(r"\d+", path.stem)
        return int(digits[-1]) if digits else 0

    best = None
    for path in sorted(folder.glob("*.film")):
        found = header(path)
        if not found or found[0] != key:
            continue
        then = found[1]
        changed = sum(then.get(name) != now.get(name) for name in then.keys() | now.keys())
        rank = changed, abs(number(path) - number(own)), path.name
        if best is None or rank < best[0]:
            best = rank, path
    return best and best[1]


def command(key, base, target, movers):
    def text(path):
        return os.fsencode(Path(path).absolute()).hex() if path else "-"

    words = ["film", key, text(base), text(target), str(len(movers))]
    for number, name, value in movers:
        words += [str(number), name.encode().hex(), value]
    return " ".join(words)


def report(words, base):
    """The worker's account of the render, for the line of JSON."""
    accepted, saved, traced, reused, pilot, n, *rest = words
    n = int(n)
    note = " ".join(rest[n:])
    return dict(
        base=Path(base).stem if accepted == "1" else None,
        changed=sorted(bytes.fromhex(name).decode() for name in rest[:n]),
        traced=int(traced),
        reused=int(reused),
        pilot=int(pilot),
        saved=saved == "1",
        **({"note": note} if note else {}),
    )
