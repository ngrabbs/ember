"""Offline regressions for the stack reference. Run with Python 3.10+."""

from pathlib import Path
from shutil import copyfile
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from pypdf import PdfReader

from export import ROOT, VIEWS, export


class Exports(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name)
        self.viewer = self.work / "EMBER-stack.html"
        self.pdf = self.work / "EMBER-stack.pdf"
        for name in [self.viewer.name, self.pdf.name, *(f"{v}.svg" for v in VIEWS)]:
            copyfile(ROOT / name, self.work / name)

    def assert_preserved(self):
        for file in (self.viewer, self.pdf):
            self.assertEqual(file.read_bytes(), (ROOT / file.name).read_bytes(), file.name)

    def test_reject_truncated_or_non_svg_in_every_view(self):
        for view in VIEWS:
            path = self.work / f"{view}.svg"
            original = path.read_text(encoding="utf-8")
            for bad in (original.rsplit("</svg>", 1)[0], "<html/>"):
                with self.subTest(view=view, input=bad[:15]):
                    path.write_text(bad, encoding="utf-8")
                    with self.assertRaisesRegex(ValueError, view):
                        export(self.work)
                    self.assert_preserved()
            path.write_text(original, encoding="utf-8")

    def test_pdf_failure_preserves_both_files(self):
        source = self.work / "isolated.svg"
        source.write_text(source.read_text(encoding="utf-8") + "\n", encoding="utf-8")
        with patch("export.PdfWriter.write", side_effect=OSError("write failed")):
            with self.assertRaises(OSError):
                export(self.work)
        self.assert_preserved()

    def test_rebuild_and_checked_in_views(self):
        export(self.work)
        self.assertEqual(self.viewer.read_bytes(), (ROOT / self.viewer.name).read_bytes())
        html = self.viewer.read_text(encoding="utf-8")
        for view in VIEWS:
            source = (ROOT / f"{view}.svg").read_text(encoding="utf-8")
            self.assertEqual(html.count(source), 1, view)
            self.assertIn("JP1/R5", source)
            self.assertIn("JP1 open", source)
            self.assertIn("one external 120 Ω", source)
            if view != "pinout":
                self.assertIn("A primary, B monitor (default)", source)
        for path in (self.pdf, ROOT / self.pdf.name):
            pages = PdfReader(path).pages
            self.assertEqual(len(pages), 2)
            self.assertIn("A primary", pages[0].extract_text())
            self.assertIn("R53", pages[1].extract_text())
            for page in pages:
                self.assertIn("JP1/R5", page.extract_text())
                self.assertIn("external 120", page.extract_text())


class BenchReference(unittest.TestCase):
    guide = (ROOT.parent / "subsystem-overview.md").read_text(encoding="utf-8")

    def test_workbook_is_historical_and_fixture_omits_both_feeds(self):
        intro = self.guide.split("## Stack and service map")[0]
        self.assertIn("[historical workbook](EMBER-Electrical-ICD-v0.2.xlsx)", intro)
        for file in ("manifest.md", "report.md"):
            self.assertIn(f"(engineering-a/{file})", intro)
        row = next(line for line in self.guide.splitlines() if "](stack/isolated.svg)" in line)
        self.assertIn("Omit and insulate both H2.45 and H2.46", row)

    def test_fixture_and_operator_sequence(self):
        fixture, stack = self.guide.split("## Startup and shutdown")[1].split("### Stack design")
        for mode in ("ACK_ONLY", "EPS_READ_ONLY"):
            self.assertIn(mode, fixture)
        self.assertIn("By default A", (ROOT.parents[2] / "README.md").read_text(encoding="utf-8"))
        self.assertIn("manual reprovisioning", stack)
        self.assertIn("at least 2 s", stack)
        for probe in ("`probe eps`", "`probe radio`"):
            self.assertLess(stack.index("no peers selected"), stack.index(probe))
        steps = ["PB15", "no peers selected", "`payload ready`", "`probe payload`",
                 "STOP capability", "`payload stop`",
                 "data saved", "unconfirmed"]
        offsets = [stack.index(step) for step in steps]
        self.assertEqual(offsets, sorted(offsets))


if __name__ == "__main__":
    unittest.main()
