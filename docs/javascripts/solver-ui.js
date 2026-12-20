/* Data-Oriented Solver - Zensical light palette lock, reading hairline,
   visitor map dynamic resize, and Buy Me a Coffee navbar + corner widget. */
(() => {
  "use strict";

  function enforceLightPalette() {
    if (document.body) {
      document.body.setAttribute("data-md-color-scheme", "default");
    }
    try {
      for (let i = localStorage.length - 1; i >= 0; i -= 1) {
        const k = localStorage.key(i);
        if (k && k.includes("__palette")) {
          localStorage.removeItem(k);
        }
      }
    } catch (_) {
      // Ignore storage restrictions
    }
  }

  function initReadingBar() {
    const existing = document.getElementById("dos-reading-bar");
    const isContentPage = /\/(getting-started|layouts|abstractions|performance|api)\//.test(
      window.location.pathname
    );

    if (!isContentPage || window.matchMedia("(prefers-reduced-motion: reduce)").matches) {
      if (existing) existing.remove();
      return;
    }

    let bar = existing;
    if (!bar) {
      bar = document.createElement("div");
      bar.id = "dos-reading-bar";
      bar.className = "g-readbar";
      bar.setAttribute("aria-hidden", "true");
      document.body.appendChild(bar);
    }

    let raf = 0;
    const render = () => {
      raf = 0;
      const doc = document.documentElement;
      const max = doc.scrollHeight - doc.clientHeight;
      const ratio = max > 0 ? Math.min(1, Math.max(0, window.scrollY / max)) : 0;
      bar.style.transform = `scaleX(${ratio.toFixed(4)})`;
    };

    const onScroll = () => {
      if (!raf) raf = window.requestAnimationFrame(render);
    };

    if (!window.__dosReadBarBound) {
      window.__dosReadBarBound = true;
      window.addEventListener("scroll", onScroll, { passive: true });
      window.addEventListener("resize", onScroll, { passive: true });
    }
    render();
  }

  function initVisitorMapResize() {
    if (window.__dosMapResizeBound) return;
    window.__dosMapResizeBound = true;
    window.addEventListener("message", (e) => {
      if (e.origin !== window.location.origin) return;
      if (!e.data || e.data.type !== "dos-visitor-map-height") return;
      const frame = document.querySelector(".dos-visitors-frame");
      const h = Number(e.data.height);
      if (frame && Number.isFinite(h) && h >= 80 && h <= 800) {
        frame.style.height = `${h + 8}px`;
      }
    });
  }

  function initHeaderSponsor() {
    if (document.getElementById("dos-nav-sponsor")) return;
    const header = document.querySelector(".md-header__inner");
    if (!header) return;
    const link = document.createElement("a");
    link.id = "dos-nav-sponsor";
    link.className = "g-nav-sponsor";
    link.href = "https://www.buymeacoffee.com/ahmed.ezzouine";
    link.target = "_blank";
    link.rel = "noopener";
    link.title = "Buy me a coffee";
    const img = document.createElement("img");
    img.src =
      "https://img.buymeacoffee.com/button-api/?text=Buy%20me%20a%20coffee&emoji=%F0%9F%8D%BE&slug=ahmed.ezzouine&button_colour=5F7FFF&font_colour=ffffff&font_family=Inter&outline_colour=000000&coffee_colour=FFDD00";
    img.alt = "Buy me a coffee";
    img.loading = "eager";
    link.appendChild(img);
    header.appendChild(link);
  }

  function refineBmcIcon() {
    const btn = document.getElementById("bmc-wbtn");
    const img = btn ? btn.querySelector("img") : null;
    if (!btn || !img) return false;
    if (img.dataset.customIcon !== "1") {
      img.dataset.customIcon = "1";
      img.src =
        "data:image/svg+xml;utf8," +
        encodeURIComponent(
          '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="#ffffff">' +
            '<path d="M12 21.35l-1.45-1.32C5.4 15.36 2 12.28 2 8.5 2 5.42 4.42 3 7.5 3c1.74 0 3.41.81 4.5 2.09C13.09 3.81 14.76 3 16.5 3 19.58 3 22 5.42 22 8.5c0 3.78-3.4 6.86-8.55 11.54L12 21.35z"/>' +
            "</svg>"
        );
      img.alt = "Sponsor";
    }
    if (btn.dataset.a11yBound !== "1") {
      btn.dataset.a11yBound = "1";
      btn.setAttribute("role", "button");
      btn.setAttribute("tabindex", "0");
      btn.setAttribute("aria-label", "Support on Buy Me a Coffee");
      btn.addEventListener("keydown", (event) => {
        if (event.key === "Enter" || event.key === " ") {
          event.preventDefault();
          btn.click();
        }
      });
    }
    return true;
  }

  function initBmcWidget() {
    if (window.__dosBmcLoaded || document.getElementById("bmc-wbtn")) {
      refineBmcIcon();
      return;
    }
    window.__dosBmcLoaded = true;
    const obs = new MutationObserver(() => {
      if (refineBmcIcon()) obs.disconnect();
    });
    obs.observe(document.body, { childList: true, subtree: true });
    setTimeout(() => obs.disconnect(), 10000);

    const s = document.createElement("script");
    s.dataset.name = "BMC-Widget";
    s.dataset.cfasync = "false";
    s.crossOrigin = "anonymous";
    s.integrity = "sha384-Ix5rVKHOmV5CEwVkvVF0OJsmX53F8y01q+sE3+b41ZLmPZWgufB7atrf9pwA7r1e";
    s.src = "https://cdnjs.buymeacoffee.com/1.0.0/widget.prod.min.js";
    s.dataset.id = "ahmed.ezzouine";
    s.dataset.description = "Support me on Buy me a coffee!";
    s.dataset.message = "";
    s.dataset.color = "#5F7FFF";
    s.dataset.position = "Right";
    s.dataset.x_margin = "18";
    s.dataset.y_margin = "18";
    s.async = true;
    s.onload = () => {
      if (!document.getElementById("bmc-wbtn")) {
        window.dispatchEvent(new Event("DOMContentLoaded"));
      }
      refineBmcIcon();
    };
    document.body.appendChild(s);
  }

  function boot() {
    enforceLightPalette();
    initHeaderSponsor();
    initBmcWidget();
    initReadingBar();
    initVisitorMapResize();
  }

  if (window.document$ && typeof window.document$.subscribe === "function") {
    window.document$.subscribe(boot);
  } else if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", boot);
  } else {
    boot();
  }
})();
