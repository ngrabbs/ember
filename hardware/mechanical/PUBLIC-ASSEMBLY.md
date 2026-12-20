# EMBER public 1U fit assembly

[Open the FreeCAD model](assembly/EMBER-1U-Public.FCStd) · [Construction script](tools/public_stack.py) · [Verified nominal measurements](interfaces/public-fit.txt)

The public model places the four-board stack, solar panels, antenna mechanism, chassis, RBF, battery pack, heat spreader, Orin module, cameras, filters and mounting hardware together. It is a seated, stowed study. Select a group and press Space to hide it. Hide Solar and Chassis to expose the stack. The FreeCAD file contains separate solids and groups. Change the Python dimensions and regenerate to change the proxy design.

| Inside | Stack | Payload |
|---|---|---|
| ![Inside](assembly/public-Interior.png) | ![Stack](assembly/public-Stack.png) | ![Orin carrier](assembly/public-Payload.png) |

## Rebuild without vendor files

On macOS with FreeCAD installed, run the following from the repository root.

```sh
cd hardware/mechanical
python3 tools/verify.py
./Public.command
```

The command creates a dated folder under generated/, saves four views and a standalone FCStd, then reopens the file in a separate process to check it. No KiCad installation, private workspace, network or supplier account is needed. Set EMBER_FREECAD_APP and EMBER_FC_RESOURCES for alternate FreeCAD installations. To test geometry without the GUI, run tools/public_stack.py in FreeCAD Python. Pass a positional FCStd path to check an existing copy. Keep Python assertions enabled.

## Geometry and provenance

- [Project solids](subsystems/flight-stack/) are isolated EMBER shapes in assembled coordinates. They include chassis and holder machining, the copper saddle and mount, RBF, antenna parts, the project-drawn JST harness, camera fit models and eight bare laminate solids. The laminates use the project board outlines and holes without populated board shapes. The [shape manifest](interfaces/project-shapes.json) pins the approved inputs. The builder starts an empty document and rejects extra BREP files.
- The camera bodies use the [InnoMaker IMX296 manual](https://github.com/INNO-MAKER/cam-imx296raw-trigger), including the 39 mm square PCB and 34 mm mounting square. The angle plug uses EMBER’s own cylindrical and rectangular [908-43200](https://www.amphenolrf.com/part/908-43200) fit surrogate. The original IGES is excluded.
- [Component extents](interfaces/placement-envelopes.json) are axis-aligned installed dimensions in mm, ordered xmin, ymin, zmin, xmax, ymax, zmax. Entries identify positions within the nominal board revision. Simple solids represent external package space. The radio mixer occupies 7.87 × 6.91 × 2.81 mm. Y3 and Y4 use the principal 5 × 7 mm bodies. Fine markings, PCB artwork, most contacts and internal details are omitted. Package boxes may overstate actual occupied space.
- Headers use two rows of 26 posts on 2.54 mm centers, 0.635 mm square pins and straight 0.88 mm openings. The 11.049 mm stack body, 12.192 mm long tails and 2.286 mm carrier tails follow the [Samtec ESQ catalog](https://suddendocs.samtec.com/catalog_english/esq_th.pdf). These are independent primitives. The H2 support has the experimental 12.70 × 2.54 mm relief. No modified catalog solid is distributed.
- The Orin proxy uses a 69.6 × 45 mm card and a processor contact envelope. Four Ø3.2 mm holes use 43.2 × 28.8 mm spacing. See the [NVIDIA thermal design guide](https://www.mouser.com/pdfDocs/Jetson_Orin_NX_Series_Orin_Nano_Series_Thermal_Design_Guide_TDG-11127-001_v11.pdf#page=27). The [TE 2309413-1](https://www.te.com/en/product-2309413-1.html) proxy uses the 9.2 mm stack class, an open mouth, locating pegs and simplified side supports. The 0.28 mm drop over 42 mm reproduces the fit study’s pose. Do not infer that the hardware requires a wedge. The card omits other component keepouts. Recheck cooling and insertion with physical hardware.
- The saved geometry uses the local SDRB-M3 EPS variant and short-tail fit assumption. The public path uses no private PCB archive, supplier solids or merged private document. The reference data are measurements. The optional private workflow remains separate.

## What the checks establish

The test verifies shape validity, group contents by shape count, key installed bounds, 52 aligned positions per header across five levels and nominal engagement at eight joints. Selected distances use FreeCAD shape comparisons with common-volume checks at contact. The 113.50 mm height is rail end to rail end. Camera and filter projections below the frame are excluded from that dimension.

| Interface | Nominal result in mm |
|---|---:|
| H2 tail to panel P1 | 1.130 |
| H2 housing to P1 | 1.301 |
| H2 relieved spacer to P1 | 1.697 |
| H1 spacer to shifted cell | 1.380 |
| Radio header housing to tray, minimum | 1.600 |
| MMCX plug to ferrite | 0.500 |
| Processor to copper saddle | 0.200 |
| Stack insertion range | 4.234–5.841 |

This is a packaging reference. The open socket omits the 260 contacts and latch flex. Its apparent clearance cannot resolve the earlier contact and latch interference. Thread forms, small hardware details and spring motion are simplified. Checks exclude full tolerance accumulation, deployment motion, assembly sequence and exhaustive pairwise interference. Use the detailed design and physical samples for fabrication.
