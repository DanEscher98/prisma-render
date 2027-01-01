"""Many Photoreal pictures on one GPU process: the frames of a film, or versions of a scene to choose from.

A GPU still pays for a new process, a device and a shader every time. Here one stays open. A few native workers
load, pack, denoise and write, and take turns on it, so it seldom waits for them. Pictures that exist are kept,
so the same command continues a job that was interrupted. A scene that fails is reported and the rest go on.
"""
from concurrent.futures import ThreadPoolExecutor
from contextlib import suppress
import json
import os
from pathlib import Path
import subprocess
import threading

import device
import export
import photo
from model import count, fields, read, require, tokens


def plan(path):
    """The list: {"photo": settings or file, "frames": [{"scene", "out", "photo"?, "smoke"?}]}. Paths are relative to it."""
    path = Path(path)
    data = read(path)
    fields(data, "frames", "photo")
    require(isinstance(data["frames"], list) and data["frames"], "expected a list of frames")
    cache = {}

    def settings(value):
        if not isinstance(value, str):
            return value
        if value not in cache:
            cache[value] = read(path.parent / value)
        return cache[value]

    jobs, seen = [], set()
    for frame in data["frames"]:
        fields(frame, "scene out", "photo smoke")
        require(isinstance(frame["scene"], str) and isinstance(frame["out"], str)
                and frame["out"].endswith(".png"), "each frame needs a scene and a .png")
        look = settings(frame.get("photo", data.get("photo")))
        require(isinstance(look, dict), "each frame needs photo settings")
        out = (path.parent / frame["out"]).resolve()
        require(out not in seen, f"two frames write {frame['out']}")
        seen.add(out)
        smoke = frame.get("smoke")
        require(smoke is None or isinstance(smoke, str) and smoke, "smoke is the file of a grid")
        jobs.append(dict(scene=path.parent / frame["scene"], out=out, photo=look,
                         smoke=path.parent / smoke if smoke else None))
    return jobs


class Batch:
    def __init__(self, binary, width, height, spp, workers, software=False, profile=False, crop=False):
        self.binary = binary
        self.width, self.height, self.spp = width, height, spp
        self.workers, self.software, self.profile = workers, software, profile
        self.crop = crop
        self.turn = threading.Lock()  # one scene on the GPU at a time
        self.local = threading.local()
        self.sessions, self.streams = [], {}

    def session(self, folder):
        """This thread's native worker, started again if it died."""
        from cli import Session

        mine = getattr(self.local, "session", None)
        if mine is None or mine.worker.poll() is not None:
            worker = subprocess.Popen([self.binary], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
            mine = self.local.session = Session(worker, folder)
            self.sessions.append(mine)
        mine.folder = folder
        return mine

    def expose(self, packet, look):
        """Trace one packet. A failed process is replaced for the next frame, never reused."""
        stride = device.stride(look, False)
        size = self.width * self.height * stride
        with self.turn:
            stream = self.streams.get(stride)
            if stream is None:
                stream = self.streams[stride] = device.PhotoStream(
                    self.width, self.spp, 1, self.software, self.height, self.profile, dedicated=True, crop=self.crop)
            try:
                return stream.push(packet, size)
            except BaseException:
                del self.streams[stride]
                with suppress(Exception):
                    stream.close()
                raise

    def render(self, job):
        from cli import document, elapsed, now, save

        start = now()
        look, scene = job["photo"], Path(job["scene"])
        require(not look.get("alpha"), "alpha needs the CPU")
        require(not (self.crop and look.get("noise")), "--crop-916 does not go with adaptive sampling (noise)")
        unsupported = device.unsupported_photo(look, photo.EXTENSIONS)
        require(not unsupported, unsupported)
        session = self.session(scene.parent)
        session.update(document(scene))
        smoke = os.fsencode(Path(job["smoke"]).resolve()) if job.get("smoke") else b""
        session.request(f"smoke {len(smoke)}", smoke)
        extra = session.photo(look)
        view = [*session.model.camera, 0, 0, 0, 1, 0, 0]  # no vapor
        loaded = now()
        packet = session.request(tokens(["photo-gpu", *view, *extra]))
        packed = now()
        body, meta = self.expose(packet, look)
        size = len(packet)
        del packet
        exposed = now()
        rgb = session.request(tokens(device.develop(look, self.width, self.spp, False, view, extra, body, self.height)), body)
        require(len(rgb) == self.width * self.height * 3, "incomplete WebGPU pixels")
        save(str(job["out"]), export.png(self.width, rgb, self.height))
        ms = lambda a, b: round((b - a) / 1e6, 1)
        return dict(
            adapter=meta.get("adapter"), software=meta["fallback"], triangles=session.stats["triangles"],
            packet_bytes=size, upload_bytes=meta.get("scene_upload_bytes"),
            load_ms=ms(start, loaded), pack_ms=ms(loaded, packed), turn_ms=ms(packed, exposed),
            gpu_ms=meta.get("compute_readback_ms"), finish_ms=ms(exposed, now()), total_ms=elapsed(start),
            **({"gpu_profile": meta["gpu_profile"]} if meta.get("gpu_profile") else {}),
        )

    def close(self):
        for stream in self.streams.values():
            with suppress(Exception):
                stream.close()
        for session in self.sessions:
            with suppress(OSError):
                session.worker.stdin.close()
            with suppress(subprocess.TimeoutExpired):
                session.worker.wait(timeout=10)
            if session.worker.poll() is None:
                session.worker.kill()


def run(args, binary, output, errors):
    from cli import elapsed, now

    start = now()
    width = count(args.width, 1, 8192)
    height = count(args.height if args.height is not None else width, 1, 8192)
    require(not args.crop_916 or width == height, "--crop-916 needs a square")
    spp = count(args.spp, 1, 256)
    workers = count(args.workers if args.workers is not None else min(6, os.cpu_count() or 1), 1, 64)
    require(not os.environ.get("PRISMA_SMOKE"), "name the smoke of each frame in the list, not in PRISMA_SMOKE")
    jobs = plan(args.list)
    todo = [job for job in jobs if not job["out"].exists()]
    failed = 0
    if todo:
        adapter = device.probe_adapter()
        require(not adapter.reason, adapter.reason)
        require(args.allow_software or not adapter.software, "Software adapter: use --allow-software for validation only")
        batch = Batch(binary, width, height, spp, workers, args.allow_software, args.profile, args.crop_916)

        def one(job):
            try:
                return job, batch.render(job), None
            except errors as error:
                return job, None, str(error) or type(error).__name__

        try:
            with ThreadPoolExecutor(workers) as pool:
                for job, done, error in pool.map(one, todo):
                    failed += error is not None
                    output(ok=error is None, event="frame", path=str(job["out"]), **(done or {"error": error}))
        finally:
            batch.close()
    output(ok=not failed, event="batch", frames=len(jobs), rendered=len(todo) - failed, kept=len(jobs) - len(todo),
           failed=failed, width=width, height=height, spp=spp, workers=workers, total_ms=elapsed(start))
    return 1 if failed else 0
