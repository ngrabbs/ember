import FreeCAD as A, Part
from pathlib import Path

root = Path(__file__).resolve().parent / "inputs"
V = A.Vector
X, Y, Z = 182.68614883, 36.207876122, -114.145706576
T = -19.755706576
O = V(X, Y, T)


def pt(x, y, z):
    return O + V(x, y, z)


def box(x, y, z, w, l, h):
    return Part.makeBox(w, l, h, pt(x, y, z))


def cyl(x, y, z, r, h):
    return Part.makeCylinder(r, h, pt(x, y, z))


def rotate(q, deg):
    s = q.copy()
    s.rotate(O, V(0, 0, 1), deg)
    return s


def bb(s):
    b = s.optimalBoundingBox(False)
    return tuple(
        round(v, 4)
        for v in (
            b.XMin - X,
            b.XMax - X,
            b.YMin - Y,
            b.YMax - Y,
            b.ZMin - T,
            b.ZMax - T,
        )
    )


def build(dest):
    def local(n):
        s = Part.Shape()
        s.read(str(root / (n + ".brep")))
        return s

    def roundbox(x, y, z, a, b, h, r):
        s = box(x, y, z, a, b, h)
        return s.makeFillet(r, [e for e in s.Edges if e.BoundBox.ZLength > h - 0.01])

    old = local("EastUnitCup")
    up = sorted(
        old.common(box(0, -15, 5.85, 55, 55, 10)).Solids, key=lambda a: a.Volume
    )
    cup = up[-1].cut(cyl(32.10, 31.465, 5, 0.39, 7)).removeSplitter()
    base = old.common(box(30, 20, -1, 14, 15, 6.65))
    stop = up[0]
    block = base.fuse(stop).fuse(stop.translated(V(0, 0, -0.21)))
    foot = box(31.65, 21.8, -0.55, 9.95, 11.65, 0.8)
    flange = roundbox(26.45, 33.5, -0.55, 11.1, 5.05, 4.4, 0.85)
    bridge = box(31.65, 30, -0.55, 5.9, 5, 2.75)
    block = block.fuse(foot).fuse(bridge).fuse(flange).removeSplitter()
    p = local("EastUnitPivot").Solids[0].CenterOfMass - O
    block = block.cut(cyl(p.x, p.y, 2.48, 2.4, 1)).removeSplitter()
    plate = local("ReleasePlate")
    block = (
        block.cut(cyl(36.1218, 27.8427, 2.32, 2.4, 0.6))
        .cut(box(31, 31, 2.2, 1.37, 2.6, 10))
        .removeSplitter()
    )
    new = {}
    for side, a in [("East", 0), ("West", 180)]:
        turn = lambda q: rotate(q, a)
        plate = plate.fuse(turn(box(31.1, 33.65, 3.85, 11, 1.5, 2))).removeSplitter()
        for i, x in enumerate([29, 35]):
            y = 36.4
            drill = cyl(x, y, -2, 1.15, 10)
            plate = plate.cut(turn(drill))
            if not a:
                block = block.cut(drill)
            for t, z in [("Screw", 0), ("Nut", -2.4)]:
                s = local("Plate" + t + "7")
                s.translate(V(x - 44.5, y - 22, z))
                new[side + "Block" + t + str(i)] = turn(s)
        new[side + "Block"] = turn(block)
        new[side + "UnitCup"] = turn(cup)
    new["ReleasePlate"] = plate
    for n, s in new.items():
        print(n, s.isValid(), len(s.Solids), bb(s), s.Placement, flush=True)
        assert s.isValid() and len(s.Solids) == 1
        s.exportBrep(str(dest / ("C" + n + ".brep")))
