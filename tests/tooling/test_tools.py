"""Test CI and documentation tools without fetching remote content."""

import io
import runpy
import struct
import sys
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

from tools.docs import check_links


class BinaryHeaders(unittest.TestCase):
    def test_architectures_and_truncated_headers(self):
        architecture = runpy.run_path(".github/scripts/check_binary_arch.py")["architecture"]
        # The PE signature can be well past the initial 64-byte DOS header.
        pe = bytearray(8198)
        pe[:2] = b"MZ"
        struct.pack_into("<I", pe, 60, 8192)
        struct.pack_into("<4sH", pe, 8192, b"PE\0\0", 0xAA64)
        elf = b"\x7fELF\x02"
        cases = [
            (pe, "arm64"),
            (pe[:-1], "not an executable"),
            (elf, "not an executable"),
            (elf + b"\x01" + bytes(12) + struct.pack("<H", 243), "riscv64"),
            (elf + b"\x01" + bytes(12) + struct.pack("<H", 21), "ppc64le"),
            (elf + b"\x02" + bytes(12) + struct.pack(">H", 21), "ppc64"),
            (b"\xcf\xfa\xed\xfe" + struct.pack("<I", 0x01000007), "x86_64"),
        ]
        with TemporaryDirectory() as tmp:
            binary = Path(tmp) / "target"
            for header, expected in cases:
                with self.subTest(expected=expected):
                    binary.write_bytes(header)
                    self.assertEqual(architecture(binary), expected)


class SiteLinks(unittest.TestCase):
    def check_page(self, html, expected):
        with TemporaryDirectory() as tmp:
            site = Path(tmp)
            (site / "index.html").write_text(html, encoding="utf-8")
            (site / "guide").mkdir()
            (site / "guide/index.html").write_text('<h1 id="build">Build</h1>', encoding="utf-8")
            output = io.StringIO()
            with patch.object(check_links, "SITE", site), redirect_stdout(output):
                self.assertEqual(check_links.main(), expected, output.getvalue())
            return output.getvalue()

    def test_internal_links_and_external_urls(self):
        log = self.check_page(
            '<a href="guide/#build">Build</a><a href="https://example.org/">External</a>'
            '<a name="start"></a><a href="#start">Top</a><a href="mailto:dev@example.org">Email</a>',
            0,
        )
        self.assertIn("Checked 2 internal links", log)
        self.assertIn("External links (not fetched): 1", log)

    def test_bad_targets_are_reported_together(self):
        log = self.check_page(
            '<a href="guide/#typo">Guide</a><img src="missing.png"><a href="/outside/">Root</a>', 1
        )
        self.assertIn("no #typo", log)
        self.assertIn("missing missing.png", log)
        self.assertIn("escaped site base", log)

    def test_escaped_markup_fails_the_build(self):
        log = self.check_page('&lt;div class="g-card"&gt;', 1)
        self.assertIn("Escaped custom HTML", log)


class BenchmarkPlots(unittest.TestCase):
    def test_optional_cache_and_heap_inputs(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "cachegrind.csv").write_text(
                "layout,kernel,n,d1_misses,ll_misses\naos,force,64,20,8\nsoa,integrate,64,10,3\n"
            )
            (root / "heapline.csv").write_text(
                "layout,split,kernel,n,peak_heap_bytes\nsoa,0,integrate,64,7168\nsoa,1,integrate,64,5120\n"
            )
            script = "tools/nbody/plot_nbody.py"
            with patch.object(sys, "argv", [script, tmp]):
                runpy.run_path(script, run_name="__main__")
            self.assertTrue((root / "fig2_cache_footprint.png").read_bytes().startswith(b"\x89PNG\r\n\x1a\n"))
