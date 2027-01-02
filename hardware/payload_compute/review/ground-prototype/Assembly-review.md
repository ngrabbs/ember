# PR 136 assembly review · 1 January 2027

The PR 136 plots retain the Fit 6 socket and capacitor lands. JLCPCB replied about the earlier Fit 6 quote. Recheck the factory files for the current quote before release.

## J3 placement

![J3 top placement verification](J3-placement.png)

[TE 2309413-1](https://www.te.com/en/product-2309413-1.html) drawing ENG_CD_2309413_7, sheet 2, and the [JLCPCB part](https://jlcpcb.com/partdetail/TEConnectivity-23094131/C2766246) identify the socket. The board position stays fixed.

| Reference for top placement | X (mm) | Y (mm) | Rotation |
| --- | ---: | ---: | ---: |
| KiCad footprint anchor in PAYLOAD-CPL.csv | 142.8000 | −105.0036 | 90° |
| Midpoint between locators | 142.7000 | −105.0036 | — |
| Pad bounding box center in PAYLOAD-JLC-CPL.csv | 147.0875 | −105.0036 | 90° |

The signal pads and two tabs together span X 137.725–156.450 and Y −143.7536 to −66.2536. The JLCPCB trial uses their bounding box center. Only the J3 X field differs from the original file. The supplier preview with this convention removed the gross left shift. This is a reference convention for that preview. Never translate the socket on the board or add the correction twice. Verify the assembler's actual origin and registration against the drawing.

- The TE pattern rotated 90° matches all 262 exported copper centers. At 0.50 mm pitch the rows are staggered by 0.25 mm. The key creates a 2.50 mm interval after contact 72 of each row. The holes are 68.80 mm apart. Both nonplated drill centers round within 0.0004 mm of nominal.
- Each 1.75 × 0.30 mm contact and 3.50 × 2.00 mm tab land matches the reference paste opening and has 0.05 mm mask expansion per edge. The nominal web between adjoining signal mask openings is 0.10 mm.
- The [socket STEP model](../../kicad/lib/Connector.3dshapes/2309413-1.step) maps to Gerber coordinates as (142.7000 − model Y, −105.0036 + model X) in mm. All 260 seating faces and both tab faces fit inside their respective lands. The smallest signal margin along the pitch axis is 0.09 mm. This nominal check excludes placement tolerances and reflow.
- [JLCPCB prepares a separate production placement file](https://jlcpcb.com/help/article/how-to-check-and-confirm-parts-placement-before-assembly). Keep **Confirm Parts Placement → Yes → Do not confirm automatically** and **Confirm Production file → Yes**. Recheck the options when reopening the quote. Inspect both locator sizes, pin 1, key, entire rows and tabs before approving assembly. Check the remaining placements too.

## C20, C21, C39 and C42

**C432929 is a supported catalog alias for the prototype.** [Mouser](https://www.mouser.com/en/ProductDetail/TDK/C3225X7R1H106K250AC?qs=P1JMDcb91o63VE%252BNwtSqAw%3D%3D) lists C3225X7R1H106KT000E as an alias of C3225X7R1H106K250AC. [DigiKey](https://www.digikey.com/en/products/detail/tdk/C3225X7R1H106K250AC/10413509) also cross-references it. [JLCPCB](https://jlcpcb.com/partdetail/TDK-C3225X7R1H106KT000E/C432929) matched eight for two boards at $2.4552 total. The rating is 10 µF ±10%, 50 V, X7R, 1210. The [TDK product specification](https://product.tdk.com/en/search/capacitor/ceramic/mlcc/info?part_no=C3225X7R1H106K250AC) specifies 3.20 ±0.40 × 2.50 ±0.30 × 2.50 ±0.30 mm and reflow soldering.

TDK publishes a wildcard item description. Confirm the [reel label](https://product.tdk.com/en/contact/faq/capacitors-0115.html) or traceable stock record, especially the K tolerance. The [older series catalog linked to C432929](https://www.lcsc.com/datasheet/C432929.pdf) alone cannot verify the reel. Do not substitute an M (±20%) part.

| Top copper and reference paste (mm) | Inside gap PA | Land length PB | Land width PC | Result |
| --- | ---: | ---: | ---: | --- |
| TDK recommendation | 2.00–2.40 | 1.00–1.20 | 1.90–2.50 | |
| C39 and C42, U18 input | 2.20 | 1.10 | 2.20 | Within range |
| C20 and C21, U8 input | 1.80 | 1.15 | 2.70 | Review gap and width |

The C20/C21 reference aperture has 0.25 mm corner radii and 3.051 mm² per land, about 26% more area than C39/C42. Review solder volume and joint shape with the assembler during the manufacturing review. A stencil adjustment alone leaves the copper outside TDK guidance. If the assembler cannot support the existing pads, revise C20/C21 to the C39/C42 pattern and recheck routing, mask, paste, DRC, parity, Gerbers and quote. Buying C2181731 does not resolve this geometry.

Both pairs bypass MAIN_STACK_IN_POS to GND. For the confirmed catalog part, the design's linear interpolation from 9.5185 µF at 6.3 V to 8.5090 µF at 10 V gives 17.89 µF typical per pair at 8.4 V. This estimate excludes worst-case bias spread, tolerance, aging and temperature. Verify at least 10 µF effective on the [U18 input](../../FiveVolt.md), input ringing, and heating under the estimated bank ripple currents of 1.30 A RMS at U18 and 1.25 A RMS at [U8](../../ThreeVolt.md) on the ground prototype.

## JLCPCB pre-order guidance · 2 January 2027 UTC

Support reviewed the Fit 6 inquiry. Final acceptance of the actual PR 136 files is still pending. Use only the PR 136 archive with the R55 BOM and placement list. The saved quote reserves no stock.

- **J3** — Support confirmed that the pad-pattern center should be used once. Provide the [placement drawing](J3-placement.png) with the current job and verify both rows, the unequal locators, tabs, pin 1 and top-side orientation in the engineer’s placement file.
- **C432929** — Support could not verify the reel or suffix equivalence before submission. During parts matching, verify the requested MPN, 10 µF ±10%, 50 V X7R, package, stock and attrition. Require approval for alternatives.
- **C20/C21** — Engineering will check the lands against the component datasheet during PCB and assembly review. The stencil engineer chooses the aperture geometry. The reference paste drawing does not specify the factory stencil. Resolve any required artwork changes before approving fabrication.
- **Manual approvals** — Keep both PCB production-file review and assembly placement review enabled. Disable automatic placement approval. Check the actual review files for this revision before release.
