# EMBER solar panel • Rev E.1 four-module fit study

This panel serves +X, −X and −Y. Keep the separate three-module +Y face for the RBF pin. No EPS or RBF design changes are included in the panel revision. Check hardware fit with a de-energized mockup before committing to a harness or fabrication.

![PHR-2 seated in the right-angle P1 header](Mated.png)

## Panel and connector

P1 is JST S2B-PH-SM4-TB(LF)(SN). Connect P1.1 to EPS input pin 1 and P1.2 to input pin 2. Red is positive, black is return. Check cavities by number at both ends. The EPS uses a different header orientation.

The PCB retains the 82.5 × 98 mm outline, 0.41116 mm thickness and four Ø3 mm mounting drills. The eight Ø2 mm plated terminal holes follow the modules on 23.8 mm centers. All three body gaps are nominally 0.80 mm. P1 is on the rear at (153.39942, 129.00000) mm in KiCad coordinates, rotated 90°. The −Y header clears the radio by 39.18 mm. The end housing is much closer at 1.35 mm.

## Clearance at the panel end

The model uses the registered SDRB-M3 EPS with four Ø3.20 mm clamp holes, the compact four-cell pack, four holders and four sets of M3 × 30 screws, spacers and nuts. The four cell positions match the M3 pack. The nominal screw-to-board radial clearance is 0.10 mm. The solar mounting pattern is independent of these clamp holes.

Minimum surface separations in mm, measured after reopening the assembly. The housing column excludes its own panel and mating header. Wire columns use maximum insulation diameter.

| Face | Plug to nearest external part | Wire to battery assembly | Wire to EPS | Wire to panel |
|---|---:|---:|---:|---:|
| +X · J7 | 2.963 | 1.190 | 1.692 | 1.671 |
| −X · J8 | 4.064 | 2.354 | 1.672 | 1.671 |
| −Y · J10 | 2.837 | 14.678 | 0.328 | 0.303 |

[Point pairs in assembly coordinates](gaps.csv) include the specific objects and zero-based solid indices. The battery group includes the holders and clamp hardware. The EPS group includes the board and its components. The panel group excludes the mating header. The plug itself leaves 0.425 mm to the rear mask. A bounding box swept over 5.5 mm of straight housing withdrawal clears adjacent parts. This checks the housing path only. Allow space to grip the plug and release wire restraints before removal.

![Pack and lead positions with the solar panels hidden](Battery.png)

[+X edge](PlusXEdge.png) · [−X edge](MinusXEdge.png) · [−Y bend](MinusYRoute.png) · [−Y EPS gap](EdgeGap.png)

## Wire forming

The modeled leads end 10 mm past their first 90° turn toward the EPS. The rest of each run, the EPS-end plug, ties and strain relief still need physical routing. Do not use these lengths as a cut list.

- **Both X faces** use an 11.5 mm straight exit. The red outer and black inner centerline radii are 17 and 15 mm. This leaves 0.80 mm to a Ø3 mm projection of the PV3 solder land with maximum insulation. Keep solder, terminal ends and any added sleeving clear.
- **−Y** needs an offset. Continuing the X-face profile straight through the turn intersects the EPS board. Within the same 11.5 mm projected exit, two opposed R16 mm arcs move both wires 1.544 mm toward the solar panel before the 90° turn. The leads then pass through a 2.0025 mm gap between the EPS edge and rear mask. At maximum insulation diameter the tightest point is 0.303 mm from the rear legend near CR4. A 0.25 mm shift toward that marking would leave about 0.05 mm. Confirm actual board bow, edge finish, wire retention and freedom from abrasion. The route needs a dry fit before use.

The keyed PHR-2 is a reconstruction from the [JST PH catalog, pp. 2–3](https://www.jst-mfg.com/product/pdf/eng/ePH.pdf) and [dimensioned housing views](https://storage.googleapis.com/media.amperka.com/products/connector-jst-ph-2-pin/media/connector-jst-ph-2-pin_design.pdf). Its overall dimensions are 5.8 × 4.5 × 6.85 mm. The 2 mm pitch and 9.6 mm seated dimension set placement. The model approximates small molded features and SPH-002T-P0.5S contacts. It cannot establish latch engagement, spring force or crimp quality. Confirm support for the thin panel with the actual header.

The candidate wire is stranded 26 AWG [Alpha Wire 3049](https://www.alphawire.com/products/wire/hook-up-wire/premium/3049), nominal OD 1.2954 mm, maximum 1.3462 mm. The minimum modeled inside bend radius is 14.33 mm at maximum OD, above ten diameters. The wire choice is a fit assumption. Any additional protection or different insulation requires a new check.

## Registered STEP files

Open [panel solids](PV-4S.step) with [copper, pads, mask and legends](Surface.step) at the same KiCad origin. Add one lead model, either [±X](PHR2-X.step) or [−Y](PHR2-Y.step). The two harness variants occupy the same P1 socket. Each reopens as five solids. No further translation or rotation is needed.
