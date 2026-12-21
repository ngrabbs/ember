"""Refresh the offline viewer and printable reference from the four SVGs.

Run with Python 3.10+, pypdf, rsvg-convert and Arial installed. The HTML
contains its own tab controls and styles. Replace only the inline diagrams.
"""

from io import BytesIO
from pathlib import Path
from subprocess import check_output
from tempfile import TemporaryDirectory
from xml.etree import ElementTree

from pypdf import PdfWriter


ROOT = Path(__file__).resolve().parent
VIEWS = ("four-board", "three-board", "isolated", "pinout")


def read_svg(path):
    svg = path.read_text(encoding="utf-8")
    try:
        root = ElementTree.fromstring(svg)
    except ElementTree.ParseError as error:
        raise ValueError(f"{path.name}: {error}") from error
    if root.tag != "{http://www.w3.org/2000/svg}svg":
        raise ValueError(f"{path.name}: expected an SVG root")
    return svg


def export(directory=ROOT):
    viewer = directory / "EMBER-stack.html"
    html = viewer.read_text(encoding="utf-8")
    # Validate the two HTML-only views as well as the printable sheets.
    for view in VIEWS:
        source = directory / f"{view}.svg"
        marker = f'<!-- {source.name} -->'
        if html.count(marker) != 1:
            raise ValueError(f"Expected one {marker} in {viewer.name}")
        start = html.index(marker) + len(marker)
        end = html.index("</section>", start)
        html = html[:start] + "\n" + read_svg(source) + html[end:]

    pdf = PdfWriter()
    pdf.add_metadata({"/Title": "EMBER | Subsystem interfaces"})
    for view in ("four-board", "pinout"):
        page = check_output(["rsvg-convert", "--format=pdf", str(directory / f"{view}.svg")])
        pdf.append(BytesIO(page))

    # Finish both files before replacing either checked-in export.
    with TemporaryDirectory(dir=directory) as tmp:
        new_viewer = Path(tmp) / viewer.name
        new_pdf = Path(tmp) / "EMBER-stack.pdf"
        new_viewer.write_text(html, encoding="utf-8")
        pdf.write(new_pdf)
        new_pdf.replace(directory / new_pdf.name)
        new_viewer.replace(viewer)


if __name__ == "__main__":
    export()
