import FreeCAD as A, Part

V = A.Vector


def fit(d, log):
    d.recompute()
    d.Label = "EMBER | Fit 6 • short payload sockets"
    ref = d.Payload
    ref.Visibility = False
    ref.Label = "As specified • long tails | hidden reference"
    src = ref.Shape.copy()
    src.Placement = A.Placement()
    sol = src.Solids
    assert len(sol) == 316
    colors = ref.ViewObject.DiffuseColor
    by = []
    pos = 0
    for s in sol:
        k = len(s.Faces)
        by.append(colors[pos : pos + k])
        pos += k
    assert pos == len(colors)
    g = d.addObject("App::DocumentObjectGroup", "PayloadFit")
    g.Label = "Fit 6 | short-tail option"

    def add(n, l, parts, c):
        o = d.addObject("Part::Feature", n)
        g.addObject(o)
        o.Label = l
        o.Shape = Part.makeCompound(parts)
        o.setExpression("Placement.Base.z", "-Dimensions.PayloadDepth")
        o.ViewObject.DisplayMode = "Shaded"
        o.ViewObject.DiffuseColor = c
        o.Visibility = True
        assert len(c) == len(o.Shape.Faces)
        return o

    keep = [
        i for i in range(316) if i not in range(127, 131) and i not in range(199, 203)
    ]
    add(
        "CarrierFit6",
        "PAYLOAD | Fit 6 except H1 and H2",
        [sol[i] for i in keep],
        [c for i in keep for c in by[i]],
    )
    for h, i in [("H1", 199), ("H2", 127)]:
        b = sol[i + 3].optimalBoundingBox(False)
        seat = b.ZMin
        tip = seat - 0.090 * 25.4
        tail = sol[i + 1].cut(Part.makeBox(100, 30, 20, V(130, -15, tip - 20)))
        assert tail.isValid() and len(tail.Solids) == 1
        print(h, seat, tip, tail.optimalBoundingBox(False), file=log, flush=True)
        parts = [sol[i], tail.Solids[0], sol[i + 2], sol[i + 3]]
        c = by[i] + [(0.94, 0.71, 0.23)] * len(tail.Faces) + by[i + 2] + by[i + 3]
        o = add("Short" + h, h + " | Samtec ESQ-126-37-G-D • fit proxy", parts, c)
        for k, val in [
            ("TailLength", 2.286),
            ("Pitch", 2.54),
            ("SocketHeight", 11.049),
        ]:
            o.addProperty("App::PropertyLength", k, "Samtec")
            setattr(o, k, val)
            o.setEditorMode(k, 1)
        d.getObject("Floating" + h).Visibility = True
        for part in ["Housing", "Contact", "Tail", "Spacer"]:
            ob = d.getObject("Bridge" + h + part)
            ob.Visibility = True
            ob.ViewObject.ShapeColor = (
                (0.15, 0.17, 0.19)
                if part in ["Housing", "Spacer"]
                else (0.94, 0.71, 0.23)
            )
    d.recompute()
    assert all(o.isValid() for o in d.Objects)
    for n in ["ShortH1", "ShortH2", "CarrierFit6"]:
        o = d.getObject(n)
        print(n, o.Shape.BoundBox, o.Visibility, file=log, flush=True)
        assert o.Shape.isValid()


def bridge(d, log, out):
    d.recompute()
    d.Label = "EMBER | Floating bridge clearance trial"
    dims = d.Dimensions
    dims.CellOffset = 1.35
    dims.H2Shift = 0.60
    d.recompute()
    o = d.BridgeH2Spacer
    print(
        "before",
        o.Shape.BoundBox,
        o.ExpressionEngine,
        o.Placement,
        o.InList,
        file=log,
        flush=True,
    )
    assert o.TypeId == "Part::Feature" and o.Visibility
    old = o.Shape.copy()
    tool = Part.makeBox(12.70, 3.54, 5, V(182.04614883, -8.969623878, -89))
    tool = tool.makeFillet(
        0.5,
        [e for e in tool.Edges if e.BoundBox.ZLength > 4.99 and e.BoundBox.YMin > -5.5],
    )
    new = old.cut(tool).removeSplitter()
    assert new.isValid() and len(new.Solids) == 1 and new.Volume < old.Volume
    new.exportStep(str(out / "H2-relief.step"))
    pl = o.Placement
    new.Placement = pl.inverse() * new.Placement
    q = Part.makeCompound(new.Solids)
    q.Placement = pl
    o.Shape = q
    o.Label = "H2 spacer | custom P1 relief • trial"
    o.ViewObject.ShapeColor = (0.04, 0.65, 0.70)
    for k, val in [("ReliefWidth", 12.7), ("ReliefDepth", 2.54), ("InsideRadius", 0.5)]:
        o.addProperty("App::PropertyLength", k, "Clearance")
        setattr(o, k, val)
        o.setEditorMode(k, 1)
    d.recompute()
    print(
        "after",
        o.Shape.BoundBox,
        o.ExpressionEngine,
        o.Placement,
        old.Volume,
        o.Shape.Volume,
        d.Cell420.Shape.BoundBox,
        file=log,
        flush=True,
    )
    assert (
        o.Placement == pl and o.ExpressionEngine and all(x.isValid() for x in d.Objects)
    )
    assert abs(d.Cell420.Shape.BoundBox.YMin - 3.570376) < 0.001
