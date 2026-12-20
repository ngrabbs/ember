"""Report the saved design's placements, visible states and geometry for regression tests."""

import json
from pathlib import Path
import FreeCAD as App
import Part

ROOT = Path(__file__).resolve().parents[1]


def record(doc):
    rows = {}
    for obj in doc.Objects:
        row = [obj.TypeId, bool(obj.Visibility)]
        if obj.isDerivedFrom("Part::Feature"):
            shape = obj.Shape
            if not shape.isNull():
                bounds = shape.optimalBoundingBox(False)
                row += [len(shape.Solids), len(shape.Faces), round(shape.Volume, 4)]
                row += [
                    round(value, 5)
                    for value in (
                        bounds.XMin,
                        bounds.YMin,
                        bounds.ZMin,
                        bounds.XMax,
                        bounds.YMax,
                        bounds.ZMax,
                    )
                ]
                row += [
                    round(value, 7) for value in obj.getGlobalPlacement().toMatrix().A
                ]
        rows[obj.Name] = row
    return rows


if __name__ == "__main__":
    doc = App.openDocument(str(ROOT / "assembly/EMBER-1U-Color.FCStd"))
    doc.recompute()
    print(json.dumps(record(doc), sort_keys=True, indent=1))


def compare(doc):
    expected = json.loads((ROOT / "interfaces/geometry.json").read_text())
    actual = record(doc)
    if expected.keys() != actual.keys():
        raise ValueError(f"Object inventory changed: {actual.keys() ^ expected.keys()}")
    changed = {}
    for name, ref in expected.items():
        now = actual[name]
        if ref[:4] != now[:4] or len(now) != len(ref):
            changed[name] = (ref[:4], now[:4])
            continue
        for i in range(4, len(ref)):
            if abs(ref[i] - now[i]) > (0.001 if i == 4 else 0.00002):
                changed[name] = (i, ref[i], now[i])
                break
    if changed:
        raise ValueError(f"Nominal geometry or visibility changed: {changed}")
    print(
        f"Matched {len(actual)} objects against the recorded geometry baseline.",
        flush=True,
    )
