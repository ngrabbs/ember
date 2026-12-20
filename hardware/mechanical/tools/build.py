import FreeCAD as A, Part

V = A.Vector
from pathlib import Path
import json, sys

root = Path(__file__).resolve().parents[1]
sys.path[:0] = [
    str(root / "subsystems/antenna/rev-c"),
    str(root / "subsystems/payload"),
    str(root / "subsystems/cameras"),
]
import design, headers, retention
from presentation import transfer


def read(p):
    return Part.read(str(p))


def register(d, steps, out):
    for name, obj in [("Payload", d.Payload), ("EPS", d.Laminate)]:
        q = Part.read(str(steps / (name + ".step")))
        q.rotate(V(), V(0, 0, 1), 90)
        off = (
            obj.Shape.Solids[-1].optimalBoundingBox(False).Center
            - q.Solids[-1].optimalBoundingBox(False).Center
        )
        q.translate(off)
        q.translate(-obj.Placement.Base)
        s = Part.makeCompound(q.Solids)
        s.Placement = obj.Placement
        s.exportBrep(str(out / (name + ".brep")))


def assemble(d, out, note):
    d.RBF.Pull = 0
    d.recompute()
    d.Label = "EMBER 1U | Fit 6 • SDRB-M3 • Rev C"
    group = d.addObject("App::DocumentObjectGroup", "FitFinish")
    group.Label = "Rev C | removable hinges"
    for file in sorted(out.glob("C*.brep")):
        n = file.stem[1:]
        if "Block" in n:
            o = d.addObject("Part::Feature", "RevC" + n)
            group.addObject(o)
            o.Label = (
                ("West" if "West" in n else "East")
                + " | "
                + (
                    "hinge block C"
                    if n.endswith("Block")
                    else "M2 nut " + n[-1]
                    if "Nut" in n
                    else "SETS M2 × 8 " + n[-1]
                )
            )
            o.ViewObject.ShapeColor = (
                (0.96, 0.45, 0.11) if n.endswith("Block") else (0.78, 0.81, 0.85)
            )
        else:
            o = d.getObject(n)
            o.Label = n + " | Rev C"
        o.Shape = read(file)
        o.Visibility = True
        assert o.Shape.isValid()
    for n in ["EndH1", "EndH2"]:
        for k in ["Housing", "Tail", "Spacer", "Contact"]:
            d.getObject(n + k).Visibility = False
    d.Payload.ViewObject.DiffuseColor = [(0.1, 0.39, 0.28)]
    d.Payload.Shape = read(out / "Payload.brep")
    d.Payload.Label = "PAYLOAD | Fit 6 • fitted H1/H2"
    V = A.Vector
    d.RaisedFrame.Shape = read(root / "subsystems/rbf/inputs" / "PrintBlank.brep")
    d.GuideBoreTool.Height = 8.15
    d.GuideBoreTool.Radius = 0.525
    d.GuideBoreTool.Placement = A.Placement(
        V(158.17704883, 190.25 - 112.293223878, -69.745707),
        A.Rotation(V(0, 0, 1), V(0, 1, 0)),
    )
    d.Entries.Shape = read(root / "subsystems/rbf/inputs" / "EntryTools.brep")
    d.Entries.Label = "Two entry tapers"
    d.RBF.GuideBore = 1.05
    d.recompute()
    assert (
        abs(
            d.Guide.Shape.Volume
            - read(root / "subsystems/rbf/inputs" / "Easy.brep").Volume
        )
        < 1e-5
    )
    d.Guide.Label = "RBF | Ø1.05 mm trial • Ø0.889 rod"
    d.Guide.ViewObject.ShapeColor = (0.04, 0.65, 0.75)
    e = d.addObject("Part::Feature", "EPSRevB")
    e.Shape = read(out / "EPS.brep")
    e.Visibility = False
    e.Label = "EPS SDRB-M3 | static reference • keep hidden"
    solids = e.Shape.Solids
    assert len(solids) == 412
    d.Parts.ViewObject.DiffuseColor = [(0.25, 0.27, 0.29)]
    d.Parts.Shape = Part.makeCompound(
        [s for i, s in enumerate(solids[:-1]) if not (53 <= i <= 61 or 216 <= i <= 224)]
    )
    d.Laminate.Shape = solids[-1]
    for n in [
        "Channel260_2",
        "Channel401_2",
        "WestRail",
        "EastRail",
        "ShortLower",
        "RecessTray",
        "CameraBase",
        "BossCenter",
        "BossCap",
        "BossShim",
    ]:
        o = d.getObject(n)
        v = o.ViewObject
        m = v.ShapeMaterial
        m.DiffuseColor = (0.77, 0.79, 0.81)
        m.AmbientColor = (0.28, 0.29, 0.31)
        m.SpecularColor = (0.68, 0.70, 0.72)
        m.Shininess = 0.50
        v.ShapeMaterial = m
        v.DisplayMode = "Flat Lines"
        v.LineWidth = 1.0
        v.LineColor = (0.27, 0.30, 0.33)
        o.addProperty("App::PropertyString", "SurfaceFinish", "Appearance")
        o.SurfaceFinish = "Satin aluminum | visual reference"
        note(n, o.Visibility, len(v.DiffuseColor), v.ShapeMaterial.DiffuseColor)
    for n in ["WestBlock", "EastBlock", "RevisedSaddle", "WestFoil", "EastFoil"]:
        v = d.getObject(n).ViewObject
        v.ShapeColor = (0.78, 0.42, 0.23)
    d.recompute()
    assert all(o.isValid() for o in d.Objects)
    for n in [
        "Payload",
        "EPSRevB",
        "Guide",
        "Parts",
        "Laminate",
        "WestBlock",
        "RevCWestBlock",
    ]:
        o = d.getObject(n)
        note(n, len(o.Shape.Solids), o.Shape.BoundBox, o.ExpressionEngine, o.Visibility)
        assert o.Shape.isValid()
    assert len(d.Payload.Shape.Solids) == 316 and d.Payload.ExpressionEngine


def build(out, steps, private):
    design.build(steps)
    d = A.openDocument(str(private / "assembly/base/E1-Harness.FCStd"))
    try:
        d.recompute()
        register(d, steps, steps)
        with (out / "build.log").open("w") as log:

            def note(*args):
                print(*args, file=log, flush=True)

            retention.build(d, out)
            assemble(d, steps, note)
            for name in (
                "EastUnitCup",
                "WestUnitCup",
                "EastBlock",
                "WestBlock",
                "ReleasePlate",
            ):
                obj = d.getObject("RevC" + name if name.endswith("Block") else name)
                obj.Shape.exportStep(str(out / (name + ".step")))
            d.Guide.Shape.exportStep(str(out / "Guide105.step"))
            for o in d.Objects:
                if "SurfaceFinish" in o.PropertiesList:
                    o.ViewObject.ShapeAppearance = [d.EastRail.ViewObject.ShapeMaterial]
            payload = next(
                row
                for row in json.loads((out / "boards.json").read_text())
                if row["name"] == "Payload"
            )
            transfer(d, payload, steps / "Payload.step", note)
            headers.fit(d, log)
            headers.bridge(d, log, out)
            d.recompute()
            assert all(o.isValid() for o in d.Objects)
            d.saveAs(str(out / "EMBER-1U.FCStd"))
    finally:
        A.closeDocument(d.Name)
