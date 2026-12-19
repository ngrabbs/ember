# +Y Rev E · RBF access

[KiCad project](../../kicad/rev_e/README.md) · [Front](top.png) · [Rear](bottom.png) · [BOM](BOM.csv) · [Polarity](polarity.csv)

![Three installed modules and the RBF opening](top.png)

Load the [panel STEP](pv_panel_RevE.step) and [surface STEP](Surface.step) at the same KiCad origin in millimetres. The first file contains 41 solids. The second contains the copper, pads, front and rear masks and legends.

The panel retains the 82.5 × 98 mm outline, 0.41116 mm stack and four Ø3 mm mounting drills on 76.2 × 91.6 mm centres. The six Ø2 mm plated terminal drills serve PV1, PV2 and PV4. MH1 is a separate Ø4.50 mm non-plated hole at KiCad X 173.06051 mm and Y 107.72360 mm. Viewed from the front, its centre is 13.59090 mm left and 48.52000 mm below the upper right mount.

FreeCAD checks against the Rev E pin and guide found 0.97 mm nominal radial clearance at the opening and 1.50 mm from the grip envelope to PV2 through the modeled travel. The guide clears the board dielectric by 0.44 mm. Allow about 0.40 mm with the rear surface layers. The hole rim is only 0.53 mm from the projected edge of PV2. Check panel bow, cell placement, pin travel and both switch contacts on an unpowered dry fit.
