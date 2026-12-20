const assert = require("node:assert/strict");
const { test } = require("node:test");

// Only model the DOM operations used by the page. Appending a script never fetches it.
class Element extends EventTarget {
  children = [];
  style = {};
  dataset = {};
  setAttribute(key, value) { this[key] = value; }
  appendChild(child) { this.children.push(child); }
  querySelector(tag) { return this.children.find(child => child.tag === tag); }
  click() { this.dispatchEvent(new Event("click")); }
}

test("documentation page", async t => {
  const body = new Element();
  const header = new Element();
  const frame = new Element();
  const origin = "https://example.org";
  const storage = ["preferences", "site__palette"];
  let boot, render, onMutation;
  globalThis.window = Object.assign(new EventTarget(), {
    location: { origin, pathname: "/data-oriented-solver/layouts/soa/" },
    document$: { subscribe(callback) { boot = callback; } },
    matchMedia: () => ({ matches: false }),
    requestAnimationFrame(callback) { render = callback; return 1; },
  });
  globalThis.document = {
    body,
    documentElement: { scrollHeight: 1200, clientHeight: 400 },
    createElement: tag => Object.assign(new Element(), { tag }),
    getElementById: id => [...body.children, ...header.children].find(child => child.id === id),
    querySelector: selector => ({
      ".md-header__inner": header,
      ".dos-visitors-frame": frame,
    })[selector],
  };
  Object.defineProperty(globalThis, "localStorage", { value: {
    get length() { return storage.length; },
    key: index => storage[index],
    removeItem: key => storage.splice(storage.indexOf(key), 1),
  }});
  globalThis.MutationObserver = class {
    constructor(callback) { onMutation = callback; }
    observe() {}
    disconnect() { onMutation = null; }
  };
  t.mock.method(globalThis, "setTimeout", () => {});
  require("../../docs/javascripts/solver-ui.js");
  boot();

  await t.test("navigation leaves user settings intact and adds only one widget", () => {
    boot();
    assert.deepEqual(storage, ["preferences"]);
    assert.equal(body["data-md-color-scheme"], "default");
    assert.equal(header.children.length, 1);
    assert.equal(header.children[0].rel, "noopener");
    const scripts = body.children.filter(child => child.tag === "script");
    assert.equal(scripts.length, 1);
    assert.equal(scripts[0].crossOrigin, "anonymous");
    assert.match(scripts[0].integrity, /^sha384-[A-Za-z0-9+/]{64}$/);
    scripts[0].onload();
  });

  await t.test("keyboard works after the sponsor button appears", () => {
    const button = document.createElement("div");
    button.id = "bmc-wbtn";
    button.appendChild(document.createElement("img"));
    body.appendChild(button);
    onMutation();
    assert.equal(onMutation, null);
    assert.equal(button.tabindex, "0");
    assert.equal(button.querySelector("img").alt, "Sponsor");
    let clicks = 0;
    button.addEventListener("click", () => { clicks += 1; });
    for (const key of ["Escape", "Enter", " "]) {
      button.dispatchEvent(Object.assign(new Event("keydown"), { key }));
    }
    assert.equal(clicks, 2);
  });

  await t.test("only same-origin map heights in range resize the frame", () => {
    function resize(sender, height) {
      const data = { type: "dos-visitor-map-height", height };
      window.dispatchEvent(new MessageEvent("message", { origin: sender, data }));
    }
    resize("https://other.example.org", 200);
    resize(origin, 79);
    resize(origin, 801);
    assert.equal(frame.style.height, undefined);
    resize(origin, 200);
    assert.equal(frame.style.height, "208px");
  });

  await t.test("reading progress follows scrolling and stays within the page", () => {
    const bar = document.getElementById("dos-reading-bar");
    for (const [offset, ratio] of [[-10, 0], [400, 0.5], [810, 1]]) {
      window.scrollY = offset;
      window.dispatchEvent(new Event("scroll"));
      render();
      assert.equal(bar.style.transform, `scaleX(${ratio.toFixed(4)})`);
    }
  });
});
