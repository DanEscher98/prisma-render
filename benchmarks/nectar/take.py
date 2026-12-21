"""Run in a fresh background Blender process; resets the scene on every take."""

import bpy, os, time, json, zipfile, ctypes as C, numpy as np
from pathlib import Path
from mathutils import Matrix, Vector
import struct, zlib, hashlib, gc

os.chdir(Path(__file__).resolve().parent)
now = time.perf_counter
lib = C.CDLL("./seed.so")
P = C.c_void_p
I = C.c_int
D = C.c_double


def connect(key, result, *args):
    f = getattr(lib, key)
    f.restype = result
    f.argtypes = list(args)


connect("generate", P, P)
connect("count", I, P, I, I)
connect("fieldData", P, P, I, I)
connect("release", None, P)
connect("setup", P, P, P)
connect("dispose", None, P)
connect("tag", D, P, I, I)
connect("renderRGB", None, P, I, I, P, P)
names = ["Fruit", "Styles", "Fibers"]


def export_png(file, raw):
    w = raw.shape[0]

    def chunk(key, value):
        return (
            struct.pack(">I", len(value))
            + key
            + value
            + struct.pack(">I", zlib.crc32(key + value))
        )

    # RGB 8 bit, lossless.
    lines = np.zeros((w, 1 + 3 * w), dtype=np.uint8)
    lines[:, 1:] = raw.reshape((w, 3 * w))
    out = b"\x89PNG\r\n\x1a\n" + chunk(
        b"IHDR", struct.pack(">IIBBBBB", w, w, 8, 2, 0, 0, 0)
    )
    out += chunk(b"IDAT", zlib.compress(lines.tobytes(), 1)) + chunk(b"IEND", b"")
    Path(file).write_bytes(out)


def arrays(g, i):
    n, t = lib.count(g, i, 0), lib.count(g, i, 1)

    def read(a, m, kind):
        return np.ctypeslib.as_array(
            (kind * (3 * m)).from_address(lib.fieldData(g, i, a))
        )

    return (
        n,
        t,
        read(0, n, C.c_float),
        read(1, n, C.c_float),
        read(2, t, I),
        np.arange(t, dtype="i") * 3,
    )


def create(g, i, s):
    n, t, pos, nor, idx, starts = arrays(g, i)
    m = bpy.data.meshes.new(names[i])
    m.vertices.add(n)
    m.loops.add(3 * t)
    m.polygons.add(t)
    m.vertices.foreach_set("co", pos)
    m.loops.foreach_set("vertex_index", idx)
    m.polygons.foreach_set("loop_start", starts)
    m.update(calc_edges=True)
    m.shade_smooth()
    m.normals_split_custom_set_from_vertices(nor.reshape(-1, 3))
    o = bpy.data.objects.new(names[i], m)
    s.collection.objects.link(o)
    bpy.context.view_layer.update()
    assert len(m.polygons) == t
    return o


def studio(s, parts):
    for i, o in enumerate(parts):
        m = bpy.data.materials.new(names[i])
        o.data.materials.append(m)
        m.use_nodes = True
        nodes = m.node_tree.nodes
        link = m.node_tree.links.new
        b = nodes.get("Principled BSDF").inputs
        b["Base Color"].default_value = [
            (0.6, 0.001, 0.003, 1),
            (0.32, 0.063, 0.009, 1),
            (0.56, 0.142, 0.062, 1),
        ][i]
        b["Roughness"].default_value = [0.235, 0.41, 0.46][i]
        if i:
            continue
        b["Specular IOR Level"].default_value = 0.205
        b["Subsurface Weight"].default_value = 0.105
        b["Subsurface Scale"].default_value = 0.061
        b["Coat Weight"].default_value = 0.045
        b["Coat Roughness"].default_value = 0.16
        tex = nodes.new("ShaderNodeTexCoord")

        def noise(freq):
            no = nodes.new("ShaderNodeTexNoise")
            no.inputs["Scale"].default_value = freq
            no.inputs["Detail"].default_value = 2.0
            link(tex.outputs["Object"], no.inputs[0])
            return no.outputs[0]

        fine = noise(217)
        bump = nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = 0.48
        bump.inputs["Distance"].default_value = 0.0034
        link(fine, bump.inputs["Height"])
        link(bump.outputs[0], b["Normal"])
        ramp = nodes.new("ShaderNodeValToRGB")
        lo, hi = ramp.color_ramp.elements
        lo.position = 0.24
        lo.color = (0.15, 0.00028, 0.0011, 1)
        hi.position = 0.76
        hi.color = (0.99, 0.004, 0.007, 1)
        mix = nodes.new("ShaderNodeMixRGB")
        mix.inputs[0].default_value = 0.45
        link(fine, mix.inputs[1])
        link(noise(6), mix.inputs[2])
        link(mix.outputs[0], ramp.inputs[0])
        link(ramp.outputs[0], b["Base Color"])
    s.world = bpy.data.worlds.new("Paper")
    s.world.use_nodes = True
    wn = s.world.node_tree.nodes
    wl = s.world.node_tree.links.new
    mix = wn.new("ShaderNodeMixRGB")
    mix.inputs[1].default_value = (0.035, 0.014, 0.025, 1)
    mix.inputs[2].default_value = (0.95, 0.86, 0.79, 1)
    wl(wn.new("ShaderNodeLightPath").outputs[0], mix.inputs[0])
    wl(mix.outputs[0], wn.get("Background").inputs[0])
    for loc, w, h, en in [
        ((-0.62, 2.56, 3.3), 2.59, 2.91, 159),
        ((-2.62, 2.34, -1.75), 2.26, 1.59, 222),
        ((2.4, 2, -1.5), 1.5, 2, 79),
    ]:
        bpy.ops.object.light_add(type="AREA", location=loc)
        o = bpy.context.object
        o.rotation_euler = (-Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        o.data.shape = "RECTANGLE"
        o.data.size = w
        o.data.size_y = h
        o.data.energy = en
        o.data.color = (1, 0.84, 0.81)
    bpy.ops.object.camera_add()
    s.camera = o = bpy.context.object
    o.matrix_world = (
        Matrix.Rotation(-0.017, 4, "X")
        @ Matrix.Rotation(-0.011, 4, "Z")
        @ Matrix.Translation((0, 0, 9))
    )
    c = o.data
    c.sensor_width = 36
    c.lens = 36 * 9 / 2.42
    c.shift_x = 0.014 / 2.42
    c.shift_y = 0.017 / 2.42
    c.dof.use_dof = True
    c.dof.focus_distance = 8.36
    c.dof.aperture_fstop = c.lens / 48


def configure(s, w, spp):
    r = s.render
    r.engine = "CYCLES"
    r.resolution_percentage = 100
    r.resolution_x = r.resolution_y = w
    s.cycles.max_bounces = 5
    s.cycles.use_denoising = True
    s.cycles.use_adaptive_sampling = False
    s.cycles.device = "CPU"
    s.cycles.samples = spp
    r.threads_mode = "FIXED"
    r.threads = 4
    s.view_settings.view_transform = "Standard"
    r.image_settings.file_format = "PNG"
    r.image_settings.color_mode = "RGB"
    r.image_settings.compression = 8


def model_digest(m):
    h = hashlib.sha256()
    trials = []
    for i in range(3):
        n, t, v, a, b, _ = arrays(m, i)
        trials.append([n, t])
        h.update(v)
        h.update(a)
        h.update(b)
    assert trials == [[68680, 136956], [13377, 26390], [442539, 147513]], trials
    return h.hexdigest()


def take(engine, index, w=1080, spp=24):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    assert len(s.objects) == 0
    configure(s, w, spp)
    path = str(Path.cwd() / f"{engine}{index}.png")
    s.render.filepath = path
    steps = (D * 3)()
    phases = (D * 3)()
    gc.collect()
    start = now()
    model = lib.generate(steps)
    generated = now() - start
    if engine == "B":
        parts = []
        for i in range(3):
            parts.append(create(model, i, s))
            phases[i] = now() - start - generated
        studio(s, parts)
        ready = now() - start
        bpy.ops.render.render(write_still=True)
        elapsed = now() - start
    else:
        scene = lib.setup(model, phases)
        ready = now() - start
        pixels = np.empty((w, w, 3), dtype="u1")
        rows = np.empty(w, dtype="d")
        lib.renderRGB(scene, w, spp, pixels.ctypes.data, rows.ctypes.data)
        lights = now() - start
        export_png(path, pixels)
        elapsed = now() - start
        lib.dispose(scene)
    assert Path(path).read_bytes()[:8] == b"\x89PNG\r\n\x1a\n"
    entry = dict(
        engine=engine,
        take=index,
        seed=list(steps),
        generated=generated,
        cells=[lib.tag(model, 0, k) for k in range(101)],
        styles=[lib.tag(model, 1, k) for k in range(91)],
        assembly=[v + generated for v in phases],
        ready=ready,
        total=elapsed,
        hash=model_digest(model),
    )
    if engine == "P":
        entry["rows"] = (rows + ready).tolist()
        entry["lights"] = lights
    lib.release(model)
    print(
        "TAKE",
        engine,
        index,
        "Generated",
        generated,
        "Assembly",
        list(phases),
        "Ready",
        ready,
        "Total",
        elapsed,
        flush=True,
    )
    return entry


report = dict(
    cpu=next(l.strip() for l in open("/proc/cpuinfo") if "model name" in l),
    version=bpy.app.version_string,
    width=1080,
    threads=4,
    spp=24,
    trials=[],
)
print("Start", report, flush=True)
for engine in "BP":
    take(engine, "warm", 192, 2)
for k, pair in enumerate(["PB", "BP", "PB"]):
    for engine in pair:
        item = take(engine, k)
        report["trials"].append(item)
        Path("takes.json").write_text(json.dumps(report))
assert len({v["hash"] for v in report["trials"]}) == 1


def selected(engine):
    items = [e for e in report["trials"] if e["engine"] == engine]
    return sorted(items, key=lambda e: e["total"])[1]["take"]


with zipfile.ZipFile("takes.zip", "w", zipfile.ZIP_STORED) as z:
    z.write("takes.json")
    for engine in "BP":
        z.write(engine + str(selected(engine)) + ".png", engine + ".png")
print("TAKES VERIFIED", flush=True)
