"""Build a new EMBER fit document from project geometry and dimensional envelopes only."""

import hashlib
import json
import math
import re
import sys
from pathlib import Path

import FreeCAD as App
import Part

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "subsystems/flight-stack"
G = json.loads((ROOT / "interfaces/geometry.json").read_text())
PCB = json.loads((ROOT / "interfaces/placement-envelopes.json").read_text())
V = App.Vector
AL, STEEL, PALE = (0.76, 0.79, 0.83), (0.56, 0.60, 0.66), (0.92, 0.87, 0.72)
GOLD, CU, ORANGE = (0.96, 0.72, 0.24), (0.81, 0.43, 0.21), (0.93, 0.43, 0.12)
BLACK, BLUE, GREEN = (0.14, 0.16, 0.19), (0.08, 0.17, 0.34), (0.09, 0.34, 0.24)
TEAL, RED = (0.04, 0.64, 0.68), (0.77, 0.10, 0.06)
CENTER = V(182.68615, 36.20788, -72)
GROUPS = (
    "Antenna",
    "Chassis",
    "Solar",
    "Radio",
    "IHU",
    "EPS",
    "Battery",
    "Thermal",
    "Bridge",
    "Payload",
    "Cameras",
)


def box(b):
    x, y, z, u, v, w = b
    return Part.makeBox(u - x, v - y, w - z, V(x, y, z))


def bounds(s):
    b = s.optimalBoundingBox(False)
    return [b.XMin, b.YMin, b.ZMin, b.XMax, b.YMax, b.ZMax]


def ref(n):
    return G[n][5:11]


def compound(parts):
    return Part.makeCompound(parts)


def axial(b, axis=2, bore=0):
    c = [(i + j) / 2 for i, j in zip(b, b[3:])]
    c[axis] = b[axis]
    unit = [0, 0, 0]
    unit[axis] = 1
    radius = min(b[i + 3] - b[i] for i in range(3) if i != axis) / 2
    height = b[axis + 3] - b[axis]
    shape = Part.makeCylinder(radius, height, V(*c), V(*unit))
    if bore:
        shape = shape.cut(Part.makeCylinder(bore, height, V(*c), V(*unit)))
    return shape


def group(n):
    if n.startswith(("Cam", "Boss", "Filter", "Rim", "Cushion", "Board")):
        return "Cameras"
    if n.startswith(("M3", "Cell")):
        return "Battery"
    if n.startswith(("PH", "Pilot", "Solar")):
        return "Solar"
    if n in (
        "Guide",
        "Grip",
        "Wire",
        "NutA",
        "NutB",
        "ScrewA",
        "ScrewB",
    ) or n.startswith(("SW1", "SW2")):
        return "EPS"
    if re.search(
        r"Unit|Plate|RevC|Latch|Anchor|Pin$|Tab$|TrayNut|ShortBolt|Retainer|Feed|Coax|Bead|AnglePlug|Ferrite|Braid|Bush|CenterLead|Insulator|Cradle|StopBridge",
        n,
    ):
        return "Antenna"
    if re.search(
        r"Foil|Pad|Block|Saddle|ChipInterface|^Bolt|Spring|^Seat|^(East|West)Screw$", n
    ):
        return "Thermal"
    return "Chassis"


def add(n, s, color=AL, section=None, label=None):
    if n in objects:
        raise ValueError(n)
    obj = doc.addObject("Part::Feature", n)
    obj.Label = label or n
    obj.Shape = s
    groups[section or group(n)].addObject(obj)
    if App.GuiUp:
        obj.ViewObject.ShapeColor = color
        obj.ViewObject.DisplayMode = "Shaded"
    objects[n] = obj
    return obj


def mechanical():
    approved = json.loads((ROOT / "interfaces/project-shapes.json").read_text())
    if set(approved) != {file.name for file in DATA.glob("*.brep")}:
        raise ValueError("Unreviewed or missing mechanical inputs")
    for file in sorted(DATA.glob("*.brep")):
        if hashlib.sha256(file.read_bytes()).hexdigest() != approved[file.name]:
            raise ValueError(file.name)
        n = file.stem
        if n.endswith("Board"):
            continue
        c = AL
        if group(n) == "Thermal":
            c = CU
        if n.startswith("M3"):
            c = PALE
        if n.startswith("Cam") and n != "CameraBase":
            c = GREEN if n.endswith("PCB") else BLACK
        if n.endswith(("Seat", "Door", "Anchor", "Keeper", "Roll")):
            c = PALE
        if n.endswith(("Primary", "Backup", "Loop", "Braid", "CenterLead")):
            c = GOLD
        if n.startswith("PH"):
            c = PALE if n.endswith("Plug") else GOLD
        if n.endswith("Positive"):
            c = RED
        if n.endswith(("Bead", "Coax", "Return", "Switch", "Plug", "Bush")):
            c = BLACK
        if n in ("Cradle", "FeedCap", "StopBridge", "Guide", "Grip"):
            c = TEAL
        add(n, Part.read(str(file)), c)
    a = ROOT / "subsystems/antenna/rev-c"
    for file in sorted(a.glob("*.step")):
        n = file.stem
        if n.endswith("Block"):
            n = "RevC" + n
        add(
            n,
            Part.read(str(file)),
            ORANGE if n.startswith("RevC") else PALE if n.endswith("Cup") else GREEN,
        )
    add("BossCap", Part.read(str(ROOT / "subsystems/cameras/FilterCap.step")))
    for band in ("750", "770", "780"):
        for kind, c, r in [
            ("Cushion", TEAL, 11.9),
            ("Filter", BLUE, 0),
            ("Rim", BLACK, 10.55),
        ]:
            n = kind + band
            add(n, axial(ref(n), bore=r), c)
    for k in (415, 417, 419, 420):
        n = "Cell" + str(k)
        add(n, axial(ref(n), 1), (0.32, 0.58, 0.45))


def header(prefix, region, h, seat, tail, bridge=False):
    """Two rows of 26 square posts. A straight bore represents each mating cavity."""
    y = -0.34962 if h == 1 else -5.42962
    x = 182.04614883
    points = [(x + (i - 12.5) * 2.54, y + j * 1.27) for i in range(26) for j in (-1, 1)]
    housing = Part.makeBox(66.548, 4.953, 8.509, V(x - 33.274, y - 2.4765, seat + 2.54))
    spacer = Part.makeBox(66.04, 5.08, 2.54, V(x - 33.02, y - 2.54, seat))
    if bridge and h == 2:
        tool = Part.makeBox(12.7, 3.54, 5, V(x, y - 3.54, seat - 1))
        tool = tool.makeFillet(
            0.5,
            [
                e
                for e in tool.Edges
                if e.BoundBox.ZLength > 4.9 and e.BoundBox.YMin > y - 0.01
            ],
        )
        spacer = spacer.cut(tool)
    cuts = compound(
        [
            Part.makeBox(0.88, 0.88, 13, V(a - 0.44, b - 0.44, seat - 1))
            for a, b in points
        ]
    )
    housing = housing.cut(cuts)
    spacer = spacer.cut(cuts)
    pins = compound(
        [
            Part.makeBox(
                0.635, 0.635, tail + 4.5, V(a - 0.3175, b - 0.3175, seat - tail)
            )
            for a, b in points
        ]
    )
    n = prefix + "H" + str(h)
    for suffix, part, c in [
        ("Housing", housing, BLACK),
        ("Spacer", spacer, TEAL if bridge else BLACK),
        ("Tail", pins, GOLD),
    ]:
        add(n + suffix, part, c, region)
    return points


def socket(b):
    """TE 2309413-1 mechanical envelope with open card mouth and two side retainers."""
    x, y, z, u, v, w = b
    base = -107.3408
    body = box((x, y, base, u, 34.3, w))
    pegs = [
        Part.makeCylinder(r, base - z, V(cx, 30.4068, z))
        for cx, r in [(148.27615, 0.70), (217.07615, 0.45)]
    ]
    body = body.cut(box((147.45, 29.95, -100.69, 217.9, 35, -99.41)))
    # Slot centerline is 3.50 mm off the card center. Leave clearance around the key.
    key = box((185.68, 30, -100.69, 186.68, 34.3, -99.41))
    wings = [box((a, 34.3, -106.45, a + 2.4, v, -98.6)) for a in (x, u - 2.4)]
    return compound([body, key, *wings, *pegs])


def module():
    # 42 mm edge-to-support distance and 0.28 mm drop in the seated fit study.
    x, y, z = 182.67615, 30.40688, -100.86144
    pivot = V(x, y + 42, z)
    card = Part.makeBox(69.6, 45, 1.0, V(x - 34.8, y, z))
    card = card.cut(Part.makeBox(1.6, 5, 2, V(x + 2.7, y - 0.1, z - 0.5)))
    for dx in (-31.8, 31.8):
        card = card.cut(Part.makeCylinder(1.45, 2, V(x + dx, y + 42, z - 0.5)))
    for dx in (-21.6, 21.6):
        for yp in (40.816876, 69.616876):
            card = card.cut(Part.makeCylinder(1.60, 2, V(x + dx, yp, z - 0.5)))
    die = Part.makeBox(22.26, 20.16, 2.826, V(x - 11.13, 45.14, z + 1))
    for name, s, c in [("OrinCard", card, GREEN), ("OrinProcessor", die, STEEL)]:
        s.rotate(pivot, V(1, 0, 0), -math.degrees(math.atan(0.28 / 42)))
        add(name, s, (0.11, 0.46, 0.25) if name == "OrinCard" else c, "Payload")


def boards():
    for n, rows in PCB.items():
        section = {
            "Parts": "EPS",
            "Radio": "Radio",
            "IHU_LC3103": "IHU",
            "CarrierFit6": "Payload",
        }.get(n, "Solar")
        base = "Laminate" if n == "Parts" else n
        board = Part.read(str(DATA / (base + "Board.brep")))
        add(base + "PCB", board, GREEN, section)
        packages = {}
        for i, b in rows.items():
            # Omit contacts internal to the carrier connector keepout.
            if (
                n == "CarrierFit6"
                and i != "88"
                and 218.1 < b[0] < 226.9
                and 2.65 < b[1] < 24.56
                and b[3] < 227
                and b[5] <= -102.49
            ):
                continue
            name = None
            c = BLACK
            p = box(b)
            x, y, z, u, v, w = b
            if n.startswith("Solar"):
                if u - x > 65 or v - y > 65:
                    c = BLUE
                elif i == ("12" if n == "SolarPlusY" else "13"):
                    name = n + "P1"
                    if n != "SolarPlusY":
                        # Clearance volume for the project-drawn, seated two-pin harness
                        env = ref(n.replace("Solar", "PH") + "Plug")
                        p = p.cut(
                            box(
                                [
                                    q + (-0.02 if i < 3 else 0.02)
                                    for i, q in enumerate(env)
                                ]
                            )
                        )
                    c = PALE
                else:
                    c = STEEL
            elif n == "Radio" and i in ("16", "158", "26", "22"):
                name = {
                    "16": "OscillatorA",
                    "158": "OscillatorB",
                    "26": "Mixer",
                    "22": "MMCXJack",
                }[i]
                c = STEEL
                if i == "22":
                    c = GOLD
                    p = axial(b, bore=1.34)
            elif n == "CarrierFit6" and i == "272":
                name = "OrinSocket"
                p = socket(b)
            elif n == "CarrierFit6" and i in ("88", "126", "203", "242"):
                name = "CarrierConnector" + i
                if i == "88":
                    # Body and locator envelope. Contacts are inside the housing.
                    pegs = [
                        Part.makeCylinder(r, -107.3408 - z, V(220.9985, cy, z))
                        for cy, r in [(3.6078, 0.70), (23.6058, 0.45)]
                    ]
                    p = compound([box([x, y, -107.3408, u, v, w]), *pegs])
                c = PALE
            elif n == "Parts" and i == "197":
                name = "InductorL3"
            elif min(u - x, v - y, w - z) < 0.28:
                c = STEEL
            elif max(u - x, v - y) < 2.5:
                c = (0.59, 0.43, 0.31)
            if name:
                add(name, p, c, section)
            else:
                packages.setdefault(c, []).append(p)
        for i, (c, pieces) in enumerate(packages.items()):
            add(n + "Packages" + str(i), compound(pieces), c, section)
    module()
    for h in (1, 2):
        for region, seat in [
            ("Radio", -35.72071),
            ("IHU", -53.12071),
            ("EPS", -70.52071),
            ("Payload", -107.34080),
        ]:
            header(region, region, h, seat, 2.286 if region == "Payload" else 12.192)
        header("Bridge", "Bridge", h, -88.93357 if h == 1 else -88.33357, 12.192, True)


def hardware():
    # Heads and shanks are clearance cylinders. No threads or drive geometry.
    for n, row in G.items():
        if not row[1] or len(row) < 11 or n in objects:
            continue
        b = ref(n)
        x, y, z, u, v, w = b
        if re.fullmatch(r"(Bolt|Seat|Spring)[ABCD]", n):
            # Thermal hardware follows the same tilt as the module, including the seats.
            a = 161.07615 if n[-1] in "AB" else 204.27615
            cy = 40.816876 if n[-1] in "AC" else 69.616876

            def pin(r, low, high):
                return Part.makeCylinder(r, high - low, V(a, cy, -100.86144 + low))

            if n.startswith("Seat"):
                shape = pin(2.42, -0.4, 0).cut(pin(1.35, -0.5, 0.1))
            elif n.startswith("Bolt"):
                shape = (
                    pin(2.1, -4.35, -3.15)
                    .fuse(pin(1.12, -3.15, -0.45))
                    .fuse(pin(0.8, -0.45, 2.85))
                )
            else:
                shape = pin(1.77, -3.15, -0.4).cut(pin(1.45, -3.2, -0.3))
            shape.rotate(
                V(182.67615, 72.40688, -100.86144),
                V(1, 0, 0),
                -math.degrees(math.atan(0.28 / 42)),
            )
            add(n, shape, STEEL)
        elif re.search("Screw|Bolt|Fastener|^Filter(Cap|Tie)", n):
            axis = (
                0
                if n in ("EastScrew", "WestScrew")
                else 1
                if n.endswith(("LowerScrew", "ScrewFit"))
                else 2
            )
            bottom = n.startswith(
                ("Filter", "Board", "M3", "Screw", "Retainer", "Bolt")
            )
            if axis != 2:
                bottom = b[axis] < CENTER[axis]
            tip = b[axis] if bottom else b[axis + 3]
            sign = 1 if bottom else -1
            head = min(b[i + 3] - b[i] for i in range(3) if i != axis) / 2
            length = b[axis + 3] - b[axis]
            thickness = (
                min(length * 0.4, max(0.5, length - round(length)))
                if head == 2
                else min(head, length * 0.4)
            )
            radius = 1.5 if n.startswith("M3") else 0.8 if head < 1.6 else 1.0
            start = [(a + c) / 2 for a, c in zip(b, b[3:])]
            start[axis] = tip
            direction = [0, 0, 0]
            direction[axis] = sign
            p, d = V(*start), V(*direction)
            s = Part.makeCylinder(head, thickness, p, d).fuse(
                Part.makeCylinder(radius, length, p, d)
            )
            add(n, s, STEEL)
        elif "Nut" in n or "Washer" in n or n.endswith(("Insulator", "SpacerFit")):
            axis = 1 if n.endswith(("Washer", "SpacerFit")) else 2
            r = (
                1.5
                if n.startswith("M3")
                else 0.8
                if n.startswith(("Nut", "Board"))
                else 1
            )
            add(n, axial(b, axis, r), PALE if n.endswith("Insulator") else STEEL)
        elif n.startswith("Pilot"):
            add(n, axial(b, 0 if "X" in n else 1), AL)
        elif n.startswith("PH") and n.endswith("Plug"):
            add(n, box(b), PALE)
        elif re.fullmatch(
            r"(NE|NW|SE|SW)(Button|Case|Flex|Backer|Leads)|SW[12](Body|Arm)", n
        ):
            add(
                n,
                axial(b) if "Button" in n else box(b),
                BLACK if n.endswith(("Body", "Case")) else STEEL,
            )


def create():
    global doc, objects, groups
    doc = App.newDocument("EMBER_Public")
    doc.Label = "EMBER 1U | nominal fit • public proxies"
    doc.License = "CC0 1.0 Universal"
    doc.LicenseURL = "https://creativecommons.org/publicdomain/zero/1.0/"
    doc.Comment = "EMBER nominal mechanical fit study. Component envelopes only. See PUBLIC-ASSEMBLY.md."

    objects = {}
    groups = {
        key: doc.addObject("App::DocumentObjectGroup", key + "Group") for key in GROUPS
    }
    for k, g in groups.items():
        g.Label = k
    mechanical()
    boards()
    hardware()
    doc.recompute()
    return doc


def validate(d):
    d.recompute()
    lookup = {o.Label: o.Shape for o in d.Objects if o.isDerivedFrom("Part::Feature")}
    if any(not o.isValid() for o in d.Objects):
        raise ValueError("FreeCAD recompute")
    for k, s in lookup.items():
        if s.isNull() or not s.isValid() or not s.Solids:
            raise ValueError(k)
    assert len(lookup) == 380
    assert all(o.Visibility for o in d.Objects if o.isDerivedFrom("Part::Feature"))
    print("Valid objects", len(lookup), flush=True)
    for n in (
        "RecessTray",
        "ShortLower",
        "AnglePlug",
        "Cell420",
        "Guide",
        "CameraBase",
        "EastRail",
        "WestRail",
    ):
        assert max(abs(a - b) for a, b in zip(bounds(lookup[n]), ref(n))) < 0.001, n
    height = bounds(lookup["RecessTray"])[5] - bounds(lookup["ShortLower"])[2]
    print("Height", height)
    assert abs(height - 113.5) < 0.001
    for k, t in [
        ("BridgeH2Spacer", "SolarMinusYP1"),
        ("BridgeH2Tail", "SolarMinusYP1"),
        ("BridgeH2Housing", "SolarMinusYP1"),
        ("BridgeH1Spacer", "Cell420"),
        ("AnglePlug", "InlineBead"),
        ("OrinCard", "OrinSocket"),
        ("OrinProcessor", "ChipInterface"),
        ("OrinProcessor", "M3ReinforcedHolder"),
        ("OrinCard", "M3ReinforcedHolder"),
        ("OrinSocket", "M3ReinforcedHolder"),
        ("OrinCard", "RevisedSaddle"),
        ("OrinProcessor", "RevisedSaddle"),
        ("OrinCard", "Cell420"),
        ("BridgeH2Spacer", "PHMinusYPlug"),
        ("BridgeH2Tail", "PHMinusYPlug"),
        ("OrinSocket", "CarrierFit6PCB"),
        ("CarrierConnector88", "CarrierFit6PCB"),
        ("OrinCard", "SeatA"),
        ("OrinCard", "SeatB"),
        ("OrinCard", "SeatC"),
        ("OrinCard", "SeatD"),
        ("PayloadH2Tail", "ShortLower"),
        ("PayloadH2Tail", "CameraBase"),
        ("PayloadH2Tail", "CamAPCB"),
        ("Wire", "Guide"),
        ("RadioH1Housing", "RecessTray"),
        ("RadioH2Housing", "RecessTray"),
        ("InductorL3", "M3WestInsulator"),
    ]:
        a, b = lookup[k], lookup[t]
        gap = a.distToShape(b)[0]
        overlap = sum(abs(s.Volume) for s in a.common(b).Solids) if gap < 0.00001 else 0
        print(k, t, round(gap, 5), round(overlap, 6), flush=True)
        assert overlap < 0.0001, (k, t, overlap)
        if k.startswith("Bridge"):
            assert gap >= 1.0
        if k.startswith("RadioH") and t == "RecessTray":
            assert gap >= 1.5
        if k == "OrinProcessor" and t == "RevisedSaddle":
            assert abs(gap - 0.20) < 0.002
        if k == "AnglePlug":
            assert abs(gap - 0.5) < 0.001
    for names, reference in [
        (("OrinCard", "OrinProcessor"), "NVIDIA_P3767"),
        (("OrinSocket",), None),
        (("Mixer",), None),
    ]:
        print(
            names,
            bounds(compound([lookup[n] for n in names])),
            ref(reference) if reference else "",
        )
    assert (
        max(
            abs(a - b)
            for a, b in zip(
                bounds(compound([lookup["OrinCard"], lookup["OrinProcessor"]])),
                ref("NVIDIA_P3767"),
            )
        )
        < 0.002
    )
    for n, index in [("OrinSocket", "272"), ("CarrierConnector88", "88")]:
        assert (
            max(
                abs(a - b) for a, b in zip(bounds(lookup[n]), PCB["CarrierFit6"][index])
            )
            < 0.001
        )
    for n, i in [("Mixer", "26"), ("OscillatorA", "16"), ("OscillatorB", "158")]:
        assert (
            max(abs(a - b) for a, b in zip(bounds(lookup[n]), PCB["Radio"][i])) < 0.001
        )
    for h in ("H1", "H2"):
        centers = []
        upper = None
        for n in ("Radio", "IHU", "EPS", "Bridge", "Payload"):
            tail = lookup[n + h + "Tail"]
            centers.append(
                sorted(
                    (round(p.CenterOfMass.x, 4), round(p.CenterOfMass.y, 4))
                    for p in tail.Solids
                )
            )
            if upper is not None:
                engagement = bounds(lookup[n + h + "Housing"])[5] - bounds(upper)[2]
                print(h, n, round(engagement, 4))
                assert 3.68 <= engagement <= 6.35
            upper = tail
        assert len(centers[0]) == 52 and all(row == centers[0] for row in centers)


if __name__ == "__main__":
    document = (
        App.openDocument(str(Path(sys.argv[1]).resolve()))
        if len(sys.argv) > 1
        else create()
    )
    validate(document)
