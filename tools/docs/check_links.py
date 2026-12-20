#!/usr/bin/env python3
"""Check every internal link, button and image in the built Zensical site."""

from __future__ import annotations

import pathlib
import sys
from html.parser import HTMLParser
from urllib.parse import unquote, urldefrag, urljoin, urlparse

SITE = pathlib.Path(__file__).resolve().parents[2] / "site"


def site_prefix() -> str:
    """Path part of site_url ("/data-oriented-solver/"), used by GitHub Pages project hosting."""
    toml = SITE.parent / "zensical.toml"
    for line in toml.read_text(encoding="utf-8").splitlines():
        if line.startswith("site_url"):
            path = urlparse(line.split("=", 1)[1].strip().strip('"')).path or "/"
            return path if path.endswith("/") else f"{path}/"
    return "/"


PREFIX = site_prefix()
BASE = f"https://site.local{PREFIX}"


class Collector(HTMLParser):
    def __init__(self) -> None:
        super().__init__()
        self.links: list[tuple[str, str]] = []
        self.ids: set[str] = set()

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if a.get("id"):
            self.ids.add(a["id"])
        if tag == "a" and a.get("name"):
            self.ids.add(a["name"])
        for attr in ("href", "src"):
            if a.get(attr):
                self.links.append((tag, a[attr]))


def target_file(url_path: str) -> pathlib.Path:
    if PREFIX != "/" and url_path.startswith(PREFIX):
        url_path = "/" + url_path[len(PREFIX) :]
    rel = unquote(url_path.lstrip("/"))
    path = SITE / rel
    if url_path.endswith("/") or path.is_dir():
        return path / "index.html"
    return path


def main() -> int:
    if not SITE.exists():
        print("site/ not found, run `zensical build` first")
        return 1

    pages: dict[pathlib.Path, Collector] = {}
    for html_file in SITE.rglob("*.html"):
        c = Collector()
        c.feed(html_file.read_text(encoding="utf-8", errors="replace"))
        pages[html_file.resolve()] = c

    broken: list[str] = []
    escaped_html: list[str] = []
    external: set[str] = set()
    checked = 0

    for page, c in sorted(pages.items()):
        raw_html = page.read_text(encoding="utf-8", errors="replace")
        if '&lt;div class="g-' in raw_html or '&lt;span class="g-' in raw_html:
            escaped_html.append(str(page.relative_to(SITE.resolve())))
        page_url = urljoin(BASE, page.relative_to(SITE.resolve()).as_posix())
        for tag, raw in c.links:
            if raw.startswith(("mailto:", "javascript:", "data:", "tel:")):
                continue
            absolute = urljoin(page_url, raw)
            parsed = urlparse(absolute)
            if parsed.netloc != urlparse(BASE).netloc:
                external.add(absolute)
                continue
            checked += 1
            no_frag, frag = urldefrag(absolute)
            resolved_path = urlparse(no_frag).path
            where = page.relative_to(SITE.resolve())
            if PREFIX != "/" and not resolved_path.startswith(PREFIX):
                broken.append(
                    f"{where}: <{tag}> {raw} -> resolved to {resolved_path} (escaped site base {PREFIX})"
                )
                continue
            target = target_file(resolved_path).resolve()
            if not target.exists():
                broken.append(
                    f"{where}: <{tag}> {raw} -> missing {target.relative_to(SITE.resolve()) if SITE.resolve() in target.parents else target}"
                )
                continue
            if frag and target.suffix == ".html":
                ids = pages.get(target, Collector()).ids
                if unquote(frag) not in ids:
                    broken.append(f"{where}: <{tag}> {raw} -> no #{frag} on that page")

    print(f"Checked {checked} internal links across {len(pages)} pages")
    print(f"External links (not fetched): {len(external)}")
    if escaped_html:
        print(f"\nEscaped custom HTML found in: {len(escaped_html)} page(s)")
        for p in escaped_html:
            print(f"  {p}")
        return 1
    if broken:
        print(f"\nBroken: {len(broken)}")
        for line in broken:
            print(f"  {line}")
        return 1
    print("No broken internal links or escaped HTML")
    return 0


if __name__ == "__main__":
    sys.exit(main())
