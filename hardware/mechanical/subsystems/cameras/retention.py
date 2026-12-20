"""Rebuild the three filter pockets and peripheral cushions in assembly coordinates."""

from pathlib import Path
import FreeCAD as App
import Part

ORIGIN = App.Vector(182.68614883, 36.207876122, -19.755706576)
CENTERS = [("750", -19.5, -19.5), ("770", 19.5, -19.5), ("780", 0, 19.5)]


def cylinder(x, y, z, radius, height):
    return Part.makeCylinder(radius, height, ORIGIN + App.Vector(x, y, z))


def build(doc, output):
    cap = Part.read(str(Path(__file__).with_name("CapBlank.brep")))
    for band, x, y in CENTERS:
        cap = cap.cut(cylinder(x, y, -123.79, 12.6, 4.1))
        lip = cylinder(x, y, -124.89, 12.24, 1.1).cut(cylinder(x, y, -125, 11.7, 1.5))
        cap = cap.fuse(lip).removeSplitter()
        ring = cylinder(x, y, -123.79, 12.45, 0.4).cut(cylinder(x, y, -124, 11.9, 1))
        doc.getObject("Cushion" + band).Shape = ring
    assert cap.isValid() and len(cap.Solids) == 1
    doc.BossCap.Shape = cap
    doc.recompute()
    cap.exportStep(str(output / "FilterCap.step"))
    free = cylinder(0, 0, 0, 12.45, 0.5).cut(cylinder(0, 0, -0.1, 11.9, 1))
    free.exportStep(str(output / "Ring-Free.step"))
