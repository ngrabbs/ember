"""Refresh the offline viewer and printable reference from the four SVGs.

Run with Python 3.10+, pypdf, rsvg-convert and Arial installed. The HTML
contains its own tab controls and styles. Replace only the inline diagrams.
"""

from io import BytesIO
from pathlib import Path
from subprocess import check_output

from pypdf import PdfWriter


ROOT = Path(__file__).resolve().parent
VIEWS = ("four-board", "three-board", "isolated", "pinout")


def export():
    viewer = ROOT / "EMBER-stack.html"
    html = viewer.read_text(encoding="utf-8")
    pdf = PdfWriter()
    pdf.add_metadata({"/Title": "EMBER | Subsystem interfaces"})
    for view in VIEWS:
        source = ROOT / f"{view}.svg"
        marker = f'<!-- {source.name} -->'
        if html.count(marker) != 1:
            raise ValueError(f"Expected one {marker} in {viewer.name}")
        start = html.index(marker) + len(marker)
        end = html.index("</section>", start)
        html = html[:start] + "\n" + source.read_text(encoding="utf-8") + html[end:]
        if view in ("four-board", "pinout"):
            page = check_output(["rsvg-convert", "--format=pdf", str(source)])
            pdf.append(BytesIO(page))

    viewer.write_text(html, encoding="utf-8")
    pdf.write(ROOT / "EMBER-stack.pdf")


if __name__ == "__main__":
    export()
