"""Build EMBER parts without any board or vendor inputs. Run under FreeCAD Python."""
from pathlib import Path
import sys
import tempfile

import FreeCAD as App
import Part

ROOT = Path(__file__).resolve().parents[1]
ANTENNA = ROOT / "subsystems/antenna/rev-c"
CAMERAS = ROOT / "subsystems/cameras"
RBF = ROOT / "subsystems/rbf"
sys.path[:0] = [str(ANTENNA), str(CAMERAS)]
import design
import retention


def check(folder, name):
    generated = Part.read(str(out / name))
    expected = Part.read(str(folder / name))
    if (not generated.isValid() or len(generated.Solids) != len(expected.Solids)
            or abs(generated.Volume - expected.Volume) > .001):
        raise ValueError(f"Check solid count, validity and volume of {name}")
    print("Verified", name)


out = ROOT / "generated/parts"
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory() as folder:
    work = Path(folder)
    design.build(work)
    for name in ["EastBlock", "EastUnitCup", "WestBlock", "WestUnitCup", "ReleasePlate"]:
        shape = Part.read(str(work / ("C" + name + ".brep")))
        shape.exportStep(str(out / (name + ".step")))
        check(ANTENNA, name + ".step")

doc = App.newDocument("FilterStudy")
try:
    for name in ["BossCap"] + ["Cushion" + band for band, _, _ in retention.CENTERS]:
        doc.addObject("Part::Feature", name)
    retention.build(doc, out)
    for name in ["FilterCap.step", "Ring-Free.step"]:
        check(CAMERAS, name)
finally:
    App.closeDocument(doc.Name)

doc = App.openDocument(str(RBF / "Guide105.FCStd"))
try:
    doc.recompute()
    if any(not obj.isValid() for obj in doc.Objects):
        raise ValueError("Invalid RBF feature tree")
    doc.Entrance.Shape.exportStep(str(out / "Guide105.step"))
    check(RBF, "Guide105.step")
finally:
    App.closeDocument(doc.Name)
