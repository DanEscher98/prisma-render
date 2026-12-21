// Shared orthographic preview controller. No scene or renderer dependency.
export function attachCamera(
  canvas,
  render,
  {
    width = 736,
    height = 981,
    panLimit = 260,
    onChange = () => {},
    onReset = () => {},
  } = {},
) {
  const controller = new AbortController();
  const listen = (target, name, handler, options = {}) =>
    target.addEventListener(name, handler, {
      ...options,
      signal: controller.signal,
    });
  const min = 0.5,
    max = 5,
    clamp = (n, a, b) => Math.max(a, Math.min(b, n));
  const pointers = new Map();
  const reduced = matchMedia("(prefers-reduced-motion: reduce)");
  let zoom = 1,
    x = 0,
    y = 0,
    yaw = 0,
    pitch = 0,
    w,
    h,
    scale,
    frame,
    pan = false;
  let view,
    previous,
    snap = true;
  function rotate(dx, dy) {
    yaw += dx;
    pitch = clamp(pitch + dy, -1.43, 1.43);
    update();
  }
  function draw(now) {
    frame = 0;
    // Interpolate projected offsets alongside zoom to keep the anchor still.
    const target = { zoom, tx: x * zoom, ty: y * zoom, yaw, pitch };
    const dt = clamp(now - previous, 1, 64);
    previous = now;
    // Time constants in ms, independent of the display refresh rate.
    const follow = 1 - Math.exp(-dt / (pointers.size ? 36 : 78));
    if (snap || reduced.matches) {
      view = target;
      snap = false;
    } else {
      for (const key in target) view[key] += (target[key] - view[key]) * follow;
      const error = Math.max(
        Math.abs(view.zoom - zoom) * 320,
        Math.abs(view.tx - target.tx),
        Math.abs(view.ty - target.ty),
        Math.abs(view.yaw - yaw) * 250 * zoom,
        Math.abs(view.pitch - pitch) * 250 * zoom,
      );
      if (error * scale > 0.28) frame = requestAnimationFrame(draw);
      else view = target;
    }
    render(
      w,
      h,
      view.zoom * scale,
      view.tx / view.zoom,
      view.ty / view.zoom,
      view.yaw,
      view.pitch,
    );
    onChange({ zoom: view.zoom, pan, atMin: zoom <= min, atMax: zoom >= max });
  }
  function update() {
    x = clamp(x, -panLimit, panLimit);
    y = clamp(y, -panLimit, panLimit);
    if (!frame) {
      previous = performance.now();
      frame = requestAnimationFrame(draw);
    }
  }
  function resize() {
    w = canvas.clientWidth;
    h = canvas.clientHeight;
    scale = Math.min(w / width, h / height) || 1;
    update();
  }
  function change(factor, cx = w / 2, cy = h / 2, dx = 0, dy = 0) {
    const old = zoom * scale;
    zoom = clamp(zoom * factor, min, max);
    x += (cx - w / 2 - dx) / old - (cx - w / 2) / (zoom * scale);
    y += (cy - h / 2 - dy) / old - (cy - h / 2) / (zoom * scale);
    update();
  }
  function reset({ instant = false, magnification = 1, offsetY = 0 } = {}) {
    if (view) view.yaw = Math.atan2(Math.sin(view.yaw), Math.cos(view.yaw));
    if (instant) snap = true;
    zoom = clamp(magnification, min, max);
    x = 0;
    y = offsetY;
    pan = false;
    yaw = pitch = 0;
    onReset();
    update();
  }
  function togglePan() {
    pan = !pan;
    update();
  }
  function gesture() {
    const [a, b] = pointers.values();
    if (!b) return a;
    return {
      x: (a.x + b.x) / 2,
      y: (a.y + b.y) / 2,
      d: Math.max(1, Math.hypot(a.x - b.x, a.y - b.y)),
    };
  }
  function point(e) {
    const bounds = canvas.getBoundingClientRect();
    return { x: e.clientX - bounds.left, y: e.clientY - bounds.top };
  }
  listen(
    canvas,
    "wheel",
    (e) => {
      e.preventDefault();
      const delta =
        e.deltaY * (e.deltaMode === 1 ? 16 : e.deltaMode === 2 ? h : 1);
      const p = point(e);
      change(
        Math.exp(clamp(-delta * (e.ctrlKey ? 0.009 : 0.0018), -0.4, 0.4)),
        p.x,
        p.y,
      );
    },
    { passive: false },
  );
  listen(canvas, "pointerdown", (e) => {
    if (pointers.size >= 2) return;
    canvas.focus({ preventScroll: true });
    canvas.setPointerCapture(e.pointerId);
    pointers.set(e.pointerId, point(e));
  });
  listen(canvas, "pointermove", (e) => {
    if (!pointers.has(e.pointerId)) return;
    const prev = gesture();
    pointers.set(e.pointerId, point(e));
    const next = gesture(),
      dx = next.x - prev.x,
      dy = next.y - prev.y;
    if (next.d || pan || e.shiftKey || e.buttons & 6) {
      change(next.d ? next.d / prev.d : 1, next.x, next.y, dx, dy);
    } else {
      const speed = Math.PI / (540 * zoom * scale);
      rotate(dx * speed, dy * speed);
    }
  });
  for (const type of ["pointerup", "pointercancel", "lostpointercapture"]) {
    listen(canvas, type, (e) => pointers.delete(e.pointerId));
  }
  listen(canvas, "contextmenu", (e) => e.preventDefault());
  listen(canvas, "dblclick", () => reset());
  listen(canvas, "keydown", (e) => {
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    const arrows = {
      ArrowLeft: [-1, 0],
      ArrowRight: [1, 0],
      ArrowUp: [0, -1],
      ArrowDown: [0, 1],
    };
    if (["Home", "Escape", "0"].includes(e.key)) reset();
    else if (e.key === "+" || e.key === "=") change(1.25);
    else if (e.key === "-") change(0.8);
    else if (Object.hasOwn(arrows, e.key)) {
      const [a, b] = arrows[e.key];
      if (pan || e.shiftKey) change(1, w / 2, h / 2, 32 * a, 32 * b);
      else rotate(a * 0.15, b * 0.15);
    } else return;
    e.preventDefault();
  });
  const observer = new ResizeObserver(resize);
  observer.observe(canvas);
  resize();
  return {
    reset,
    change,
    togglePan,
    update,
    get span() {
      return h / scale;
    },
    dispose() {
      controller.abort();
      observer.disconnect();
      cancelAnimationFrame(frame);
    },
  };
}
