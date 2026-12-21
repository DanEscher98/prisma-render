// Run with Playwright Chromium after make preview. Route static files in memory.
const { chromium } = require("playwright");
const assert = require("node:assert/strict");
const fs = require("node:fs");
(async () => {
  const browser = await chromium.launch({
    args: ["--no-sandbox", "--enable-unsafe-swiftshader"],
  });
  try {
    const page = await browser.newPage({
      viewport: { width: 390, height: 844 },
      hasTouch: true,
      reducedMotion: "reduce",
    });
    const errors = [];
    page.on("pageerror", (e) => {
      errors.push(e.message);
      console.error(e);
    });
    page.on("console", (m) => {
      if (m.type() === "error") {
        errors.push(m.text());
        console.error(m.text());
      }
    });
    await page.route("**/*", (r) => {
      const path = new URL(r.request().url()).pathname.slice(1) || "index.html";
      if (!/^[\w.-]+\.(html|m?js)$/.test(path)) return r.abort();
      return r.fulfill({
        path: "build/preview/" + path,
        contentType: path.endsWith(".html") ? "text/html" : "text/javascript",
      });
    });
    await page.addInitScript(() => {
      const request = requestAnimationFrame.bind(window);
      window.trace = [];
      window.requestAnimationFrame = (cb) => {
        if (cb.name !== "draw") return request(cb);
        window.moving = true;
        return request((t) => {
          window.moving = false;
          cb(t);
          trace.push(parseInt(document.querySelector("output").textContent));
        });
      };
    });
    await page.goto("https://preview.test/");
    await page.waitForSelector("#notice", { state: "hidden", timeout: 12000 });
    assert.equal(await page.locator("html").getAttribute("lang"), "en");
    assert.equal(await page.locator("#light").innerText(), "HDR light");
    const idle = () => page.waitForFunction(() => !window.moving);
    const zoom = async (val) => {
      await idle();
      assert.equal(await page.locator("output").innerText(), val + "%");
    };
    const shot = async (name) => {
      await idle();
      const png = await page.screenshot({
        clip: { x: 0, y: 227, width: 390, height: 390 },
      });
      if (name) fs.writeFileSync("build/" + name + ".png", png);
      return png;
    };
    for (const id of ["strawberry", "raspberry"]) {
      await page.tap("#" + id);
      const fruit = id === "strawberry" ? "Strawberry" : "Raspberry";
      assert.equal(await page.locator("#" + id).innerText(), fruit);
      assert((await page.locator("canvas").getAttribute("aria-label")).startsWith(fruit));
      const front = await shot(id + "-front-hdr");
      await page.tap("#light");
      assert(!(await shot(id + "-front-original")).equals(front));
      await page.tap("#light");
      assert((await shot()).equals(front));
      await page.mouse.move(72, 410);
      await page.mouse.down();
      await page.mouse.move(220, 455, { steps: 3 });
      await page.mouse.up();
      const side = await shot(id + "-side-hdr");
      assert(!side.equals(front));
      await page.tap("#light");
      assert(!(await shot(id + "-side-original")).equals(side));
      await page.tap("#light");
      assert((await shot()).equals(side));
      await page.tap("#home");
      assert((await shot()).equals(front));
      console.log(id, "PASS rotated, toggled HDR without losing pose, reset");
    }
    await page.tap("#strawberry");
    await page.tap("#macro");
    await zoom(220);
    await page.tap("#macro");
    await zoom(100);
    const c = await page.context().newCDPSession(page);
    const touch = (type, pts) =>
      c.send("Input.dispatchTouchEvent", {
        type,
        touchPoints: pts.map((x, id) => ({ x, y: 420, id })),
      });
    await touch("touchStart", [145, 245]);
    await touch("touchMove", [95, 295]);
    await touch("touchEnd", []);
    await zoom(200);
    const before = await shot();
    await page.tap("#move");
    await touch("touchStart", [160]);
    await touch("touchMove", [230]);
    await touch("touchEnd", []);
    assert(!(await shot()).equals(before));
    await page.tap("#home");
    await zoom(100);
    await page.emulateMedia({ reducedMotion: "no-preference" });
    await page.mouse.move(195, 420);
    await page.evaluate(() => (trace.length = 0));
    await page.mouse.wheel(0, -120);
    await page.waitForFunction(() => trace.length > 0);
    await zoom(124);
    const values = await page.evaluate(() => trace.slice());
    assert(
      values.some((v) => v > 100 && v < 124) &&
        values.every((v, i) => !i || values[i - 1] <= v),
    );
    console.log("PASS wheel", values, "pinch, pan and macro");
    await page.emulateMedia({ reducedMotion: "reduce" });
    await page.tap("#home");
    await zoom(100);
    await page.screenshot({ path: "build/mobile.png" });
    await page.setViewportSize({ width: 1280, height: 800 });
    await page.locator("canvas").focus();
    await page.keyboard.press("=");
    await zoom(125);
    await page.keyboard.press("0");
    await zoom(100);
    await page.screenshot({ path: "build/desktop.png" });
    assert.deepEqual(errors, []);
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
