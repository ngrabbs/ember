# EMBER 1U mechanical design

[**Open EMBER in FreeCAD**](assembly/EMBER-1U-Public.FCStd) · [Interior views, fit checks and sources](PUBLIC-ASSEMBLY.md)

![EMBER 1U assembled](assembly/public-Assembly.png)

The public proxy assembly and eight individual parts build without supplier downloads. The separate high-detail study uses [five local inputs](REDISTRIBUTION.md).

## Public assembly

From hardware/mechanical run `./Public.command` on a Mac with FreeCAD installed. This builds a new document from project-owned geometry and dimensional proxies, renders four views and checks the saved model. See [the assembly guide](PUBLIC-ASSEMBLY.md) for assumptions and limits.

## Public part build

On macOS with Python 3 and FreeCAD installed, run from the repository root.

```sh
cd hardware/mechanical
python3 tools/verify.py
./Parts.command
```

The headless build writes to generated/parts and checks imported solid counts, validity and volumes. On other platforms, run tools/parts.py with a Python interpreter configured for FreeCAD and Part. The macOS launcher uses /Applications/FreeCAD.app/Contents/Resources by default. Override EMBER_FC_RESOURCES if necessary.

- [Antenna Rev C](subsystems/antenna/rev-c/) includes the removable plate, two cups, two bolt-on hinge blocks and their [generator](subsystems/antenna/rev-c/design.py). Use the matching set. The two block exports have been regenerated to match the fit study at 562.914 mm³ each.
- [Filter retention](subsystems/cameras/) includes the pocketed cap and free ring. The [generator](subsystems/cameras/retention.py) also models the fitted cushions.
- [RBF](subsystems/rbf/) includes the [editable guide trial](subsystems/rbf/Guide105.FCStd) with a 1.05 mm bore. Confirm fit before machining.

STEP files use assembly coordinates. Check orientation before printing. These parts are prototype studies.

## Optional private fit study

For an authorized local copy, point EMBER_PRIVATE_CAD at the directory containing assembly/ and interfaces/ in the private mechanical workspace. Do not copy that tree into this checkout. The command below assumes the working directory is hardware/mechanical.

```sh
export EMBER_PRIVATE_CAD="/absolute/path/to/private/hardware/mechanical"
python3 tools/verify.py --full
./Refresh.command
open generated/Latest/index.html
```

The full build requires a macOS graphical session, FreeCAD and KiCad 10 with its standard 3D library. It verifies the pinned inputs, renders four PCBs, applies the RBF, camera, antenna and payload changes to the E.1 harness and compares the saved assembly to [605 reference objects](interfaces/geometry.json). Review verified.log and colors.log. An unsuccessful run leaves the previous Latest intact. Use KICAD_CLI, EMBER_MODELS and EMBER_FREECAD_APP to override app locations.

The nominal model uses the SDRB-M3 EPS, long-tail source artwork, a short-tail payload proxy and custom H2 relief. Recorded clearances are 1.130 mm to panel P1 and 1.380 mm to Cell420. The tests measure nominal geometry. They do not qualify the design or the connector retention.

Keep high-detail generated files local, including visualizations, interchange files, logs and saved assemblies. See the [review](REDISTRIBUTION.md) before adding assets.
