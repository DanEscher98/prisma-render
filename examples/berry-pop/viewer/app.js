import { attachCamera } from "./camera.mjs";
const canvas = document.querySelector("canvas");
const byId = (id) => document.getElementById(id);
const notice = byId("notice");
try {
  if (!canvas.getContext("webgl2", { antialias: true, alpha: false }))
    throw Error("WebGL 2 unavailable");
  const scene = await import("./scene.js");
  const { studioUniforms } = await import("./studio.js");
  const less = byId("less"),
    more = byId("more"),
    move = byId("move"),
    label = document.querySelector("output");
  const raspberry = byId("raspberry"),
    strawberry = byId("strawberry"),
    macro = byId("macro"),
    light = byId("light");
  const camera = attachCamera(canvas, scene.draw, {
    onChange({ zoom, atMin, atMax, pan }) {
      const value = Math.round(zoom * 100) + "%";
      if (label.textContent !== value) label.textContent = value;
      less.disabled = atMin;
      more.disabled = atMax;
      move.setAttribute("aria-pressed", String(pan));
      notice.hidden = true;
    },
    onReset() {
      macro.textContent = "Macro";
    },
  });
  function select(isStrawberry) {
    scene.select(isStrawberry);
    raspberry.setAttribute("aria-pressed", String(!isStrawberry));
    strawberry.setAttribute("aria-pressed", String(isStrawberry));
    canvas.setAttribute(
      "aria-label",
      (isStrawberry ? "Strawberry" : "Raspberry") +
        ". Drag to rotate, scroll or pinch to zoom. Double-click to reset.",
    );
    macro.hidden = !isStrawberry;
    camera.reset({ instant: true });
  }
  raspberry.onclick = () => select(false);
  strawberry.onclick = () => select(true);
  macro.onclick = () => {
    if (macro.textContent !== "Macro") {
      camera.reset();
      return;
    }
    camera.reset({
      magnification: 2.2,
      offsetY: Math.max(100, 296 - (camera.span * 0.2) / 2.2),
    });
    macro.textContent = "Full";
  };
  function illuminate(enabled) {
    studioUniforms.useStudio.value = enabled;
    light.setAttribute("aria-pressed", String(enabled));
    light.textContent = enabled ? "HDR light" : "Original light";
    camera.update();
  }
  light.onclick = () => illuminate(!studioUniforms.useStudio.value);
  illuminate(new URLSearchParams(location.search).get("light") !== "original");
  less.onclick = () => camera.change(0.8);
  more.onclick = () => camera.change(1.25);
  move.onclick = camera.togglePan;
  const home = byId("home");
  home.onclick = () => camera.reset();
  home.addEventListener("pointerup", (e) => {
    if (
      e.pointerType === "touch" &&
      home.contains(document.elementFromPoint(e.clientX, e.clientY))
    )
      camera.reset();
  });
  canvas.addEventListener("webglcontextrestored", () => camera.update());
  select(location.hash !== "#raspberry");
  if (location.hash === "#macro") macro.click();
  document.querySelector("nav").hidden = false;
  document.querySelector(".fruit").hidden = light.hidden = false;
} catch (error) {
  notice.textContent =
    "Could not open the 3D model. Check that WebGL 2 is enabled and reload the page.";
  console.error(error);
}
