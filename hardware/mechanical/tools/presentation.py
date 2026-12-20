"""Run inside FreeCAD GUI from the generated refresh macro. Never edit board shapes."""

import FreeCAD as App, FreeCADGui as Gui, ImportGui, Part
from pathlib import Path
import json, math, traceback, collections

V = App.Vector


def transfer(doc, row, step, log):
    name = row["obj"]
    obj = doc.getObject(name)
    shape = obj.Shape
    rotation = App.Rotation(V(0, 0, 1), row["angle"])
    tmp = App.newDocument("BoardColours")
    try:
        ImportGui.insert(str(step), tmp.Name)
        tmp.recompute()
        # Use the board laminate itself as the registration datum in both models.
        ref = Part.read(str(step)).Solids[-1]
        pcb = shape.Solids[-1]
        offset = pcb.optimalBoundingBox(False).Center - rotation.multVec(
            ref.optimalBoundingBox(False).Center
        )
        buckets = collections.defaultdict(list)

        def cell(p):
            return tuple(round(x * 1000) for x in p)

        for part in tmp.Objects:
            if not part.isDerivedFrom("Part::Feature") or part.Shape.isNull():
                continue
            s = part.Shape.copy()
            s.Placement = part.getGlobalPlacement()
            colors = part.ViewObject.DiffuseColor
            for i, f in enumerate(s.Faces):
                p = rotation.multVec(f.CenterOfMass) + offset
                color = tuple(colors[i if len(colors) > 1 else 0][:3])
                buckets[cell(p)].append((p, f.Area, color))
        count = sum(map(len, buckets.values()))
        log(name, "offset", offset, "source faces", count)
    finally:
        App.closeDocument(tmp.Name)
    result = []
    missed = []
    for idx, f in enumerate(shape.Faces):
        p = f.CenterOfMass
        area = f.Area
        x, y, z = cell(p)

        def score(c):
            return (c[0] - p).Length + abs(c[1] - area)

        best = min(buckets.get((x, y, z), ()), key=score, default=None)
        if best is None or score(best) > 1e-5:
            pool = (
                c
                for u in range(x - 1, x + 2)
                for v in range(y - 1, y + 2)
                for w in range(z - 1, z + 2)
                for c in buckets.get((u, v, w), ())
            )
            best = min(pool, key=score, default=None)
        if (
            best is None
            or (best[0] - p).Length > 0.001
            or abs(best[1] - area) > max(0.001, area * 1e-5)
        ):
            missed.append(idx)
            result.append((0.32, 0.39, 0.42))
        else:
            result.append(best[2])
    log(
        name,
        "faces",
        len(result),
        "missing",
        len(missed),
        "colors",
        len(set(result)),
        "sample",
        missed[:8],
    )
    if missed or count != len(result) or len(set(result)) < 5:
        raise RuntimeError(
            name
            + " source differs from assembly or color import failed. Check STEP revision before publishing."
        )
    obj.ViewObject.DisplayMode = "Shaded"
    obj.ViewObject.DiffuseColor = result
    row.update(
        faces=len(result),
        unmatched=missed,
        colors=len(set(result)),
        solids=len(shape.Solids),
        placement=str(obj.Placement),
        expressions=str(obj.ExpressionEngine),
    )


def refresh(out, source, steps):
    rows = json.loads((out / "boards.json").read_text())
    with (out / "colors.log").open("w") as fh:

        def log(*args):
            print(*args, file=fh, flush=True)

        try:
            d = App.openDocument(str(source))
            d.recompute()
            original = {
                o.Name: o.Visibility
                for o in d.Objects
                if o.isDerivedFrom("Part::Feature")
            }
            for row in rows:
                step = steps / (row["name"] + ".step")
                row["palette"] = "Current KiCad STEP"
                transfer(d, row, step, log)
            App.setActiveDocument(d.Name)
            d.recompute()
            assert all(o.isValid() for o in d.Objects)
            view = Gui.activeDocument().activeView()

            def frame(normal, height, center, file):
                normal.normalize()
                r = App.Rotation(V(1, 0, 0), V(), normal, "ZXY")
                p = center + normal * 400
                view.setCamera(
                    "#Inventor V2.1 ascii\nOrthographicCamera {\n position %f %f %f\n orientation %f %f %f %f\n nearDistance 1\n farDistance 800\n focalDistance 400\n height %f\n}"
                    % (p.x, p.y, p.z, r.Axis.x, r.Axis.y, r.Axis.z, r.Angle, height)
                )
                Gui.updateGui()
                view.saveImage(str(out / file), 1600, 1300, "Current")

            def visible(names):
                for key in original:
                    d.getObject(key).Visibility = key in names

            names = [r["obj"] for r in rows]
            visible(names)
            frame(V(0.4, -1, 0.32), 152, V(183, 36, -70), "Stack.png")
            for row in rows:
                visible([row["obj"]])
                center = (
                    d.getObject(row["obj"])
                    .Shape.Solids[-1]
                    .optimalBoundingBox(False)
                    .Center
                )
                frame(V(0.35, -0.72, 1), 135, center, row["name"] + "-CAD.png")
            assert all(r["palette"] == "Current KiCad STEP" for r in rows)
            cols = d.EPSRevB.ViewObject.DiffuseColor
            seq = []
            start = 0
            for i, s in enumerate(d.EPSRevB.Shape.Solids):
                stop = start + len(s.Faces)
                if i == 411:
                    d.Laminate.ViewObject.DiffuseColor = cols[start:stop]
                elif not (53 <= i <= 61 or 216 <= i <= 224):
                    seq += cols[start:stop]
                start = stop
            assert len(seq) == len(d.Parts.Shape.Faces)
            d.Parts.ViewObject.DiffuseColor = seq
            d.Parts.ViewObject.DisplayMode = "Shaded"
            show = {n for n, v in original.items() if v}
            fitted = {"ShortH1", "ShortH2", "CarrierFit6"}
            bridge = {n for n in show if n.startswith("BridgeH")}
            assert len(bridge) == 8 and "Payload" not in show and fitted <= show
            visible(fitted | bridge | {"EPSRevB", "Radio", "IHU_LC3103"})
            frame(V(0.4, -1, 0.32), 152, V(183, 36, -70), "Stack.png")
            visible(fitted)
            frame(V(0.35, -0.72, 1), 135, V(183, 36, -108), "Payload-CAD.png")
            visible(
                fitted
                | bridge
                | {
                    "Parts",
                    "Laminate",
                    "CamAPCB",
                    "CamBPCB",
                    "BoardA3Nut",
                    "BoardB1Nut",
                    "BoardA3Screw",
                    "BoardB1Screw",
                    "CameraBase",
                }
            )
            frame(V(0.16, -1, 0.06), 73, V(182, -2, -96), "Headers.png")
            frame(V(0.10, -1, -0.08), 30, V(182, 0, -107), "Gap.png")
            visible(
                {"BridgeH2Spacer", "BridgeH2Housing", "BridgeH2Tail", "BridgeH2Contact"}
            )
            frame(V(0.22, -0.55, -1), 18, V(188, -6, -88), "Relief.png")
            p1 = d.addObject("Part::Feature", "PanelDetailOnly")
            p1.Shape = d.SolarMinusY.Shape.Solids[13]
            p1.ViewObject.ShapeColor = (0.92, 0.87, 0.75)
            p1.ViewObject.LineWidth = 1.0
            d.recompute()
            visible(bridge | {"PHMinusYPlug", "PHMinusYPositive", "PHMinusYReturn"})
            frame(V(1, -0.07, 0.04), 21, V(187, -7, -87), "End.png")
            frame(V(0.12, -0.51, -1), 23, V(187, -7, -88), "Socket.png")
            d.removeObject("PanelDetailOnly")
            d.recompute()
            visible(bridge | {"Cell420", "Cell417", "M3Holder416", "M3Holder418"})
            frame(V(-0.12, -0.35, -1), 37, V(158, 3, -86), "Cell.png")
            visible(show)
            frame(V(0.62, -1, 0.50), 223, V(183, 36, -73), "Assembly.png")
            d.saveAs(str(out / "EMBER-1U-Color.FCStd"))
            (out / "colors.json").write_text(json.dumps(rows, indent=2))
            log("saved", d.FileName)
            (out / "finished").write_text("ok")
        except Exception:
            traceback.print_exc(file=fh)
            (out / "finished").write_text("failed")
