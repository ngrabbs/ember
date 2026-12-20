"""Refresh local board artwork and publish only verified FreeCAD revisions."""

import argparse, datetime, json, os, shutil, subprocess, tempfile, zipfile
from pathlib import Path
from xml.etree import ElementTree
from html import escape
import render_boards, run_color

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
DEST = ROOT / "generated"
LATEST = DEST / "Latest"
FC = Path(
    os.getenv("EMBER_FC_RESOURCES", "/Applications/FreeCAD.app/Contents/Resources")
)
MODEL = "EMBER-1U-Color.FCStd"


def publish(source, out, update=True):
    rows = json.loads((out / "colors.json").read_text())
    assert [r["obj"] for r in rows] == [r["obj"] for r in render_boards.BOARDS]
    assert "Reopened and verified" in (out / "verified.log").read_text(errors="replace")
    cards = []
    with zipfile.ZipFile(out / MODEL) as z:
        gui = ElementTree.fromstring(z.read("GuiDocument.xml"))
        for r in rows:
            assert (
                not r["unmatched"] and render_boards.sha(Path(r["pcb"])) == r["sha256"]
            )
            view = gui.find(".//ViewProvider[@name='%s']" % r["obj"])
            raw = z.read(
                view.find(".//Property[@name='ShapeAppearance']/MaterialList").get(
                    "file"
                )
            )
            count = int.from_bytes(raw[:4], "little")
            assert count == r["faces"] and len(raw) >= 4 + 24 * count
            assert len({raw[i : i + 4] for i in range(8, 4 + 24 * count, 24)}) >= 5
            name = r["name"]
            note = escape(" ".join(r["missing"]))
            cards.append(
                f'<article><a href="{name}.png"><img src="{name}.png"></a><h2>{name}</h2>'
                f'<a href="{name}-CAD.png">FreeCAD view</a> · {escape(r["palette"])}<p>{note}</p></article>'
            )
    for stem in ["Assembly", "Stack"] + [
        r["name"] + suffix for r in rows for suffix in ("", "-CAD")
    ]:
        assert (out / (stem + ".png")).read_bytes()[:8] == b"\x89PNG\r\n\x1a\n"
    (out / "index.html").write_text(
        """<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>EMBER | 1U</title><style>body{background:#10212a;color:#edf4ef;font:16px/1.5 system-ui;margin:4% auto;width:92%;max-width:1180px}
main{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(385px,100%),1fr));gap:22px}
article{padding:18px;background:#20343e;border-radius:14px}img{width:100%;border-radius:6px}
a{color:#82ded2}h2{margin:8px 0}p{color:#ffce91}</style>
<h1>EMBER &nbsp; / &nbsp; 1U</h1><a href="EMBER-1U-Color.FCStd">FreeCAD assembly</a> · <a href="colors.json">Revision details</a>
<h2>Mechanical assembly</h2><main><a href="Assembly.png"><img src="Assembly.png"></a>
<a href="Stack.png"><img src="Stack.png"></a></main><h2>Current KiCad renders</h2><main>"""
        + "".join(cards)
        + "</main>"
    )
    (out / "source.json").write_text(
        json.dumps(dict(source=str(source), sha256=render_boards.sha(source)), indent=2)
    )
    if update:
        if LATEST.exists() and not LATEST.is_symlink():
            raise FileExistsError(LATEST)
        link = DEST / (".latest-" + out.name)
        link.symlink_to(out.name)
        os.replace(link, LATEST)
    print("Verified", out / "index.html")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", nargs="?", type=Path)
    parser.add_argument(
        "--output", type=Path, help="Separate study folder, leaves Latest unchanged"
    )
    args = parser.parse_args()
    from local_inputs import verify_local
    private = verify_local()
    source = args.source.resolve(strict=True) if args.source else None
    nominal = source is None
    out = (
        args.output or DEST / datetime.datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    ).resolve()
    out.mkdir(parents=True)
    print("Output", out, flush=True)
    digest = render_boards.sha(source) if source else None
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        render_boards.export(out, tmp, private)
        run_color.run(source, out, tmp, private)
        source = source or out / "EMBER-1U.FCStd"
        with (out / "verified.log").open("w") as log:
            subprocess.run(
                [FC / "bin/python", HERE / "check_presentation.py", source, out]
                + (["--nominal"] if nominal else []),
                env={**os.environ, "PYTHONPATH": str(FC / "lib")},
                stdout=log,
                stderr=subprocess.STDOUT,
                check=True,
            )
        if digest and digest != render_boards.sha(source):
            raise ValueError("Source changed during refresh")
        publish(source, out, args.output is None)


if __name__ == "__main__":
    main()
