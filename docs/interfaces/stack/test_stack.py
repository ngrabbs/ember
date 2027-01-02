"""Offline regressions for the stack reference. Run with Python 3.10+."""

from pathlib import Path
import posixpath
import re
from shutil import copyfile
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from xml.etree import ElementTree
from zipfile import ZipFile

from pypdf import PdfReader

from export import ROOT, VIEWS, export

WORKBOOK = "EMBER-Electrical-ICD-v0.2.xlsx"


def workbook_rows(name):
    """Read the saved worksheet by name. Excel may reorder the XML parts."""
    with ZipFile(ROOT.parent / WORKBOOK) as book:
        def xml(path):
            return ElementTree.fromstring(book.read(path))

        sheet = xml("xl/workbook.xml").find(f".//{{*}}sheet[@name='{name}']")
        rel_id = sheet.get("{http://schemas.openxmlformats.org/officeDocument/2006/relationships}id")
        target = xml("xl/_rels/workbook.xml.rels").find(f"{{*}}Relationship[@Id='{rel_id}']")
        path = posixpath.normpath(posixpath.join("xl", target.get("Target"))).lstrip("/")
        strings = []
        if "xl/sharedStrings.xml" in book.namelist():
            strings = ["".join(item.itertext()) for item in xml("xl/sharedStrings.xml")]
        for row in xml(path).findall(".//{*}sheetData/{*}row"):
            values = {}
            for cell in row.findall("{*}c"):
                value = cell.findtext("{*}v", "")
                if cell.get("t") == "s":
                    value = strings[int(value)]
                elif cell.get("t") == "inlineStr":
                    value = "".join(cell.itertext())
                values[cell.get("r").rstrip("0123456789")] = value
            yield values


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

    def test_workbook_and_fixture_references(self):
        intro = self.guide.split("## Stack and service map")[0]
        self.assertIn(f"[electrical ICD workbook]({WORKBOOK})", intro)
        self.assertNotIn("awaits reconciliation", intro)
        for file in ("manifest.md", "report.md"):
            self.assertIn(f"(engineering-a/{file})", intro)
        row = next(line for line in self.guide.splitlines() if "](stack/isolated.svg)" in line)
        self.assertIn("Omit and insulate both H2.45 and H2.46", row)

    def test_workbook_interconnects(self):
        header, *rows = workbook_rows("Interconnect")
        self.assertIn("EPS-fed", header["E"])
        self.assertIn("BQ-06", header["K"])
        pads = {f"H{h}.{n}" for h in (1, 2) for n in range(1, 53)}
        self.assertCountEqual([r["A"] for r in rows], pads)
        signals = {"H1.1", "H1.3", "H2.29", "H2.30", "H2.31", "H2.32"}
        feeds = {"H2.45", "H2.46"}
        for r in rows:
            pin = r["A"]
            with self.subTest(pin=pin):
                self.assertEqual(r["C"], pin)
                self.assertEqual(r["F"], pin)
                self.assertEqual(r["E"], pin if pin in signals | feeds else "No conductor")
                self.assertEqual(r["K"], pin if pin in signals else "No conductor")
                if pin in feeds:
                    self.assertEqual(r["J"], "Omit and insulate")

    def test_workbook_ground_configuration(self):
        panels = next(r for r in workbook_rows("Interfaces") if r["A"] == "SRC-01")
        for face in ("+Y at J9", "+X J7", "−X J8", "−Y J10"):
            self.assertIn(face, panels["C"])
        self.assertIn("Rev E.1", panels["C"])
        self.assertIn("CR1", panels["D"])
        stages = {row["A"] for row in workbook_rows("Bench stages")}
        self.assertTrue({f"BQ-{n:02d}" for n in range(1, 8)} <= stages)

    def test_workbook_contacts_match_icd(self):
        icd = (ROOT.parent / "electrical.md").read_text(encoding="utf-8")
        expected = {}
        for line in icd.splitlines():
            cells = [c.strip(" `") for c in line.strip("|").split("|")]
            match = re.fullmatch(r"(H[12])\.(\d+)(?:–(\d+))?", cells[0])
            if match and len(cells) == 6:
                header, first, last = match.groups()
                for pad in range(int(first), int(last or first) + 1):
                    expected[header, pad] = cells[1:5]
        self.assertEqual(len(expected), 104)
        headings, *contacts = workbook_rows("Stack contacts")
        self.assertIn("Fit 6", headings["G"])
        self.assertEqual(len(contacts), len(expected))
        for r in contacts:
            pin = r["A"], int(r["B"])
            self.assertEqual([r[c] for c in "DEFG"], expected.pop(pin), pin)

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
