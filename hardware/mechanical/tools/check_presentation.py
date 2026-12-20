"""Compare source and saved assembly in a fresh FreeCAD process."""

import FreeCAD as App, json, sys, zipfile
from pathlib import Path

source, out = map(Path, sys.argv[1:3])
rows = json.loads((out / "colors.json").read_text())
saved = out / "EMBER-1U-Color.FCStd"
assert zipfile.ZipFile(saved).testzip() is None


def check_stack(doc, out):
    import Part

    for obj, target, ref in [
        ("BridgeH2Tail", doc.SolarMinusY.Shape.Solids[13], 1.130),
        ("BridgeH2Housing", doc.SolarMinusY.Shape.Solids[13], 1.301),
        ("BridgeH2Spacer", doc.SolarMinusY.Shape.Solids[13], 1.697),
        ("BridgeH1Spacer", doc.Cell420.Shape, 1.380),
    ]:
        gap = doc.getObject(obj).Shape.distToShape(target)[0]
        print(obj, gap, flush=True)
        assert abs(gap - ref) < 0.001
    for name, file in [
        ("Guide", "Guide105"),
        ("BossCap", "FilterCap"),
        ("BridgeH2Spacer", "H2-relief"),
        ("ReleasePlate", "ReleasePlate"),
        ("RevCEastBlock", "EastBlock"),
        ("RevCWestBlock", "WestBlock"),
        ("EastUnitCup", "EastUnitCup"),
        ("WestUnitCup", "WestUnitCup"),
    ]:
        shape = Part.read(str(out / (file + ".step")))
        assert (
            shape.isValid()
            and abs(shape.Volume - doc.getObject(name).Shape.Volume) < 0.001
        ), file
    print("Reopened and verified generated part exports.", flush=True)


def inspect(path):
    doc = App.openDocument(str(path.resolve()))
    doc.recompute()
    try:
        assert all(o.isValid() for o in doc.Objects)
        if path == saved and "--nominal" in sys.argv:
            import baseline

            baseline.compare(doc)
            check_stack(doc, out)
        report = {}
        for row in rows:
            obj = doc.getObject(row["obj"])
            q = obj.Shape
            assert q.isValid()
            b = q.optimalBoundingBox(False)
            report[obj.Name] = dict(
                solids=len(q.Solids),
                faces=len(q.Faces),
                volume=round(q.Volume, 5),
                bounds=[
                    round(v, 6)
                    for v in (b.XMin, b.YMin, b.ZMin, b.XMax, b.YMax, b.ZMax)
                ],
                placement=str(obj.Placement),
                expressions=str(obj.ExpressionEngine),
                top=round(q.Solids[-1].optimalBoundingBox(False).ZMax, 6),
            )
        if doc.getObject("RecessTray"):
            report["height"] = round(
                doc.RecessTray.Shape.optimalBoundingBox(False).ZMax
                - doc.ShortLower.Shape.optimalBoundingBox(False).ZMin,
                6,
            )
        report["objects"] = sorted(o.Name for o in doc.Objects)
        print(
            path.name, {k: v for k, v in report.items() if k != "objects"}, flush=True
        )
        return report
    finally:
        App.closeDocument(doc.Name)


before = inspect(source)
after = inspect(saved)
assert before == after, "Assembly changed beyond appearance"
print(
    "Reopened and verified board bounds, solids, volume, placements, expressions and object inventory."
)
