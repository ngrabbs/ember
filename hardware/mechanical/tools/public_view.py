"""Create a fresh standalone document. Run this only in the dedicated GUI worker."""

from pathlib import Path
import FreeCAD as App
import FreeCADGui as Gui
import public_stack as model

V = App.Vector


def render(out):
    doc = model.create()
    Gui.updateGui()
    view = Gui.activeDocument().activeView()

    def frame(name, normal, height, center, sections=None):
        for section, group in model.groups.items():
            group.Visibility = sections is None or section in sections
        normal.normalize()
        rotation = App.Rotation(V(1, 0, 0), V(), normal, "ZXY")
        pos = center + normal * 400
        view.setCamera(
            "#Inventor V2.1 ascii\nOrthographicCamera {\n position %f %f %f\n orientation %f %f %f %f\n nearDistance 1\n farDistance 800\n focalDistance 400\n height %f\n}"
            % (pos.x, pos.y, pos.z, *rotation.Axis, rotation.Angle, height)
        )
        Gui.updateGui()
        view.saveImage(str(out / (name + ".png")), 1600, 1300, "Current")

    frame(
        "Stack",
        V(0.4, -1, 0.32),
        165,
        V(183, 36, -70),
        {"Radio", "IHU", "EPS", "Bridge", "Payload"},
    )
    frame("Payload", V(0.32, -0.65, 1), 136, V(183, 36, -104), {"Payload"})
    frame(
        "Interior",
        V(0.61, -1, 0.36),
        201,
        model.CENTER,
        set(model.groups) - {"Solar", "Chassis"},
    )
    frame("Assembly", V(0.62, -1, 0.50), 219, model.CENTER)
    doc.recompute()
    assert all(o.Visibility for o in model.objects.values())
    doc.saveAs(str(out / "EMBER-1U-Public.FCStd"))
    App.closeDocument(doc.Name)
