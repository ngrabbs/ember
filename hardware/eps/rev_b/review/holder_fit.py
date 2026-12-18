"""Overlay for a default-origin KiCad 10 STEP export. All dimensions in mm.
Run with build123d 0.14.0. The fork is a gauge for available space only.
"""
from math import sqrt
from pathlib import Path

from build123d import (
    Align, Box, Compound, Cylinder, Pos, RegularPolygon, export_step,
    extrude, import_step,
)

SEAT = 1.510  # laminate surface of the reviewed STEP
BASE = (Align.CENTER, Align.CENTER, Align.MIN)


def stack(reference, y):
    washer = Cylinder(2.50, 0.50, align=BASE) - Cylinder(1.35, 0.50, align=BASE)
    nut = extrude(RegularPolygon(5 / sqrt(3), 6), amount=2)
    nut -= Cylinder(1.25, 2, align=BASE)
    fork = Box(4.20, 5.70, 10, align=BASE) - Box(5, 5.10, 6.60, align=BASE)
    tip = Cylinder(1.25, 5.99, align=BASE)
    shapes = []
    for label, shape, z in [
        ("washer", washer, 0), ("nut", nut, .5),
        ("thread envelope", tip, 0), ("removable gauge", fork, .5),
    ]:
        placed = Pos(177.0136, -y, SEAT + z) * shape
        placed.label = reference + " " + label
        assert placed.is_valid and len(placed.solids()) == 1
        shapes.append(placed)
    assert abs(shapes[3].distance_to(shapes[1]) - .05) < 1e-6
    assert abs(shapes[3].distance_to(shapes[2]) - 1.11) < 1e-6
    return shapes


if __name__ == "__main__":
    parts = stack("H4", 84.0936) + stack("H6", 127.0936)
    assembly = Compound(children=parts, label="EPS holder access")
    output = Path(__file__).with_name("Holder-fit.step")
    export_step(assembly, output)
    check = import_step(output)
    assert check.is_valid and len(check.solids()) == 8
    assert abs(assembly.volume - check.volume) < 1e-5
    print("Verified eight solids and both tool gaps")
