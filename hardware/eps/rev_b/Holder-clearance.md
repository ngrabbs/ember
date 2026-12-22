# Rear battery holder access at H4 and H6

> **Historical fit study.** These views and dimensions predate SDRB-M3. Do not use this study to select clamp hardware or locate J4 or the RBF switches. See the [frozen board](README.md#mechanical-changes).

**Ground demo · Centered CAD fit passes · Physical dry fit required**

Use a small nylon washer under each top nut. Hold the nut stationary with a narrow fork and turn the screw from the underside. The existing holes stay in place. A cylindrical 6.8 mm socket envelope interferes with L3 and C55 at H4 and just catches R33 at H6.

![Component-side view of the two nuts with opposing fork jaws and nearby pads](review/Holder-fit.png)

## Parts and orientation

Use one of each per hole for the recessed rear holder.

| Item | Dimensions in mm | Assembly |
| --- | --- | --- |
| [BelMetric SF2.5X30TXSS](https://belmetric.com/content/A-PDF_Drawings/SF2.5X30TXSS.pdf) | M2.5 × 0.45, length 30, 90° head, T8 | Seat in the matching holder countersink underneath the EPS. Recheck projection with the actual stack. |
| [Nylon washer, DIN 433 dimensions](https://www.westfieldfasteners.co.uk/Nylon-Washer-M2.5.html) | 2.7 ID × **5.0 OD** × 0.5 | Center on the top ground land. This replaces the 5.5 OD spacer in the fit study. Check actual OD before use. |
| M2.5 hex nut | 5.0 across flats × 2.0 tall | With the solar connectors at the top, align two opposing flats parallel to the top edge. Nut points face left and right. |

The 3 mm plated bores and 5 mm lands are grounded. The washer separates the bearing face from the board. The screw can still contact ground. The nut corners overhang the washer. Keep the corners and tool clear of solder, particularly R33 pad 1 at +3V3.

## Fit and access

Both holes are at KiCad X = 177.0136 mm. H4 is at Y = 84.0936 mm and H6 at Y = 127.0936 mm. The checks use the fitted board STEP, aligned rear holder hardware, maximum L3 envelope and actual top mask plots. All gaps below are centered and in mm.

| Minimum clearance | H4 | H6 |
| --- | ---: | ---: |
| Washer to component | 0.669 to L3 | 0.824 to R33 |
| Washer to adjacent mask opening | 0.614 to C55.2 | 0.699 to R33.1 |
| Aligned nut to component | 0.379 to C55 | 0.824 to R33 |
| Fork to component | 0.319 to L3 | 0.474 to R33 |

The fork gauge is 4.20 along PCB X, 5.70 along Y and 10 tall. A 5.10 wide slot opens upward from the bottom for 6.60, leaving two 0.30 blades. The lower ends stop level with the top of the washer. The modeled screw extends 5.99 above the board, leaving 1.11 below the bridge. The gauge defines available space only. Check jaw rigidity and fit on a spare nut before using a tool on the board.

1. Disconnect the pack and panels. Fit the holder before installing adjacent boards. Center both screws and washers and start both nuts by hand.
2. Lower the fork vertically onto the two flats. Hold still while turning the T8 from underneath. Withdraw vertically. Avoid any tool swing or side load on components.
3. Check both gaps under magnification before and after tightening. For the demo, target at most 0.20 mm combined approach from placement, play, tilt and tool offset, with at least 0.10 mm of measured clearance throughout. Stop and recenter if necessary. Screw play alone allows 0.25 mm radial offset. Another 0.05 mm of jaw play would leave just 0.019 mm at H4 before placement error.
4. Confirm the washer remains flat and the nut corners, solder joints and screw tip remain clear. Check for unintended shorts with the board unpowered. Torque, washer compression, actual tool strength and assembled tolerances still require a bench check.

## Reproduce the check

Import the [STEP overlay](review/Holder-fit.step) alongside the [default-origin fitted board export](Models.md#opening-the-assembly) without applying a transform. The overlay uses the KiCad STEP frame with negative Y and a laminate top at Z = 1.510 mm. It contains two washers, nuts, exposed screw envelopes and removable gauges. Hide the gauges after checking access. The screw envelopes omit threads and the below-board hardware. The [build123d source](review/holder_fit.py) regenerates this overlay. It is separate from the PCB and placement files.
