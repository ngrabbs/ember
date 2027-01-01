# PAYLOAD compute assembly review

[KiCad project](kicad/payload_compute_20261124.kicad_pro) · [Fit 6 clearances](review/ground-prototype/clearance.png) · [Previous top view](review/Top3D.png) · [Previous bottom view](review/Bottom3D.png)

The historical renders predate Fit 6. The STEP inventory includes PR 136. Use the current PCB for placement and the [Fit 6 review](review/ground-prototype/README.md) for the changed interfaces.

Open the PCB in KiCad 10 with the standard 3D libraries installed and press **Alt+3**. Check `KICAD10_3DMODEL_DIR` if standard packages are missing. From the [project directory](kicad/), export the fitted board with

```sh
kicad-cli pcb export step --no-dnp --subst-models -o PAYLOAD.step payload_compute_20261124.kicad_pcb
```

The KiCad 10.0.0 export matched the placement list by reference for **150 of 150 fitted positions**, including both bottom capacitors. Of these, 139 use standard KiCad shapes and 11 use project-local models. C51 and R53 are DNP. Seven holes and three test pads have no fitted part. The module, Wi-Fi card, fan plug, fasteners, cables and adjacent stack boards require separate fit checks.

## Model sources

| Positions | Model and scope |
| --- | --- |
| H1, H2 | Unchanged [Samtec ESQ-126-39-G-D](https://www.samtec.com/products/esq-126-39-g-d) by CADENAS / PARTsolutions, [CC BY-ND 4.0](https://creativecommons.org/licenses/by-nd/4.0/). [Source and attribution](../comms/kicad/lib/3dmodels/README.md). The project copy has SHA-256 `74b4283cfed5c8c78ba292e10f46646105e2a2c046924ea6af4397359437c229`. KiCad applies rotation (−90°, 0°, −90°) and Z offset +2.54 mm. |
| J2 | Original simplified ACES 50275-00471-003 model from [50275 Rev N, sheet 1](https://www.acesconn.com/upload/product_file/50275-xxxxx-xxx-aces%20rev-N.pdf). Nominal 6.73 × 3.20 mm housing, maximum installed height 4.30 mm, 1.25 mm pitch and 2.30 mm tails. The packaging cover is omitted. Contact tips and latch details are approximate. |
| U18 | Original simplified [TI TPS543620](https://www.ti.com/lit/ds/symlink/tps543620.pdf) model from RPY0014A drawing 4225171/D. Nominal 3.0 × 2.5 mm body, maximum height 1.0 mm. |
| U19 | Original simplified [TI TPS22990](https://www.ti.com/lit/ds/symlink/tps22990.pdf) model from DML0010A drawing 4222524/A. Nominal 2.0 × 3.0 mm body, maximum height 0.8 mm. |
| C39, C42, C54, R35 | KiCad 1210 capacitors and 0603 resistor. The capacitor model height is 2.5 mm. |
| U1, U3, U5, U11, U13–U16, U20, U21 | KiCad SOT-23-5 or SOT-23-6 according to pin count. |
| U6 | Original simplified [TI RXN0008A](https://www.ti.com/lit/ds/symlink/tps22992.pdf#page=28) clearance envelope, maximum 1.35 × 1.35 × 0.80 mm. Approximate contacts. Verify 0.4 mm pitch, pin 1 at upper right on the board, 0.04 mm per-side mask expansion and 1:1 paste against the assembly process. |
| U2, U7, U12, U17, U22 | KiCad TSOT-23-6, SC-70-6 (U7), UQFN-10, VSSOP-8 and SOIC-8 respectively. |
| J1, J3–J6 | Existing project models for TE 2199230-4, TE 2309413-1 and Amphenol SFW15R-1STE1LF. |

The three original models are for fit review. Check the drawings for terminal detail, land patterns, paste and tolerances. In particular, review U18 corner lands and the U19 exposed pad and joined output before approving a stencil.

## Fit and remaining decisions

The new U6 and C66 boxes clear one another by 0.705 mm. Across 11,026 bounding-box pairs, the same 20 overlaps remain as at the shared reset checkpoint. This check excludes mating hardware.

The shared reset revision covered all 148 fitted references. Across 10,878 bounding-box pairs, the 20 overlapping pairs are a subset of the C54 assembly. Removing R29 eliminated its box overlap with J3. No retained footprint, model or placement changed. The earlier solid check found only H1 and H2 touching, with zero common volume. The current comparison checked bounding boxes only.

- **C54** has 0.705 mm nominal bounding-box clearance to C49 and C50, 1.345 mm to L2 and 1.405 mm to J3. No other part intersects the box of C54 or any of the three shifted capacitors. These are nominal model separations. Verify body tolerances and the installed module. C49, C50 and C52 moved in Y by +0.304, −0.210 and +0.309 mm respectively. C49, C54 and J3 carry their references on F.Fab. J3 itself stayed fixed.
- **J2** moved from (166.30, 148.60) to (166.30, 147.35) mm at pin 1. The previous housing extended 0.56 mm past the straight lower edge. The nominal housing is now about 0.68 mm inside the outline at the closest point near the curved cutout. The fabrication outline, silk and courtyard now follow the housing. The only track edit shortened the 0.60 mm wide fan supply by 1.25 mm. Pin 1 connects to In1.Cu and In4.Cu. Pins 3 and 4 remain unused.
- **Fan assembly** needs a finished-hole check. The board specifies 0.64 mm versus 0.50 mm in the ACES layout. The nominal rectangular lead diagonal is about 0.47 mm and the independent upper dimension limits give about 0.58 mm. Check lead corner geometry, plating tolerance, solder fill, mating access and the placement origin with the assembler before changing drill size.
- **H1 and H2** meet at the spacer faces with zero modeled common volume. A section through the PCB verified all 104 stack tails and four J2 pins within 0.001 mm of the hole centers. Nominal H2 body clearance to the nearest MH1/MH2 copper is about 0.38 mm. Verify real paired sockets, screw heads, washers, and tail protrusion under the board.
- **J1 and J3** have 0.850 mm separation along X and 1.025 mm minimum modeled surface separation after shifting J1 and MH7 to X = 125.900 mm. The [planned AzureWave card](https://www.giadatech.com/vancheerfile/files/2025/3/AW-CB375NF-Datasheet.pdf#page=22) at 22.15 mm width clears H1 by 0.341 mm at nominal alignment. The assumed 2.33 mm underside height leaves 0.580 mm above U22. Check actual card, antenna, insertion, header play and lateral tolerances. Keep the MH7 insulating seat at or below 4 mm diameter and check its 0.295 mm nominal margin to reset copper.
- **MH5 and MH6** provide exposed plated GND seats. Confirm the [NVIDIA support geometry](https://forums.developer.nvidia.com/uploads/short-url/eUgfZtVGkZ3B8V26oSSEbS3rZHL.pdf#page=22) for the 9.2 mm socket class, including 6.57 ±0.10 mm height. Prefer conductive 4 mm round feet with less than 0.20 mm total offset. A full 4.5 mm across-flats hex has only 0.123 mm nominal clearance to a masked 3.3 V via at MH5. Confirm screw head clearance, torque and bond resistance before installing the module.

## Courtyard review

KiCad 10.0.0 reported six overlaps before the courtyard update and none afterward. Both saved and refilled checks included schematic parity and all track errors. No rules or exclusions changed. Oversized outlines on a disposable copy triggered the six original footprint pairs again.

| Footprints | Updated placement boundary | Evidence and limits |
| --- | --- | --- |
| H1, H2 | Each front rectangle is 5.08 × 66.75 mm. Their edges meet on the spacer seam. The rear rectangles are 4.84 × 65.80 mm, extending 0.25 mm beyond the outer pad edges. | The spacer spans 5.08 mm. The 66.548 mm housing has 0.101 mm at each end. The shared PAYLOAD footprint uses the tight end allowance from [EPS Rev B H2](../eps/kicad/libraries/Ember_Stack.pretty/Samtec_ESQ-126-39-G-D_EMBER_H2.kicad_mod). The nearest other modeled body is R25, at least 0.516 mm from H1 in plan view. |
| MH1–MH4 | The shared round mounting pad uses a 3.40 mm front radius as on the [EPS stack holes](../eps/kicad/libraries/Ember_Stack.pretty/MountingHole_3.18mm_Plated_6.35mmPad_RoundCourtyard.kicad_mod). A 3.675 mm rear radius reserves space on the opposite face. | The 3.18 mm drill and 6.35 mm pad remain unchanged. MH1 and MH2 centers are 3.556 mm from H2’s nominal body. The nearest front courtyard boundaries are 0.055 mm apart. Check actual washers, fastener offset and assembly tolerances. |
| J1, J3 | The front courtyards have a 0.050 mm gap. J3 is unchanged. | The [TE 2199230-4](https://www.te.com/en/product-2199230-4.html) body spans 21.9 mm. The Fit 6 boundary extends 0.325 mm beyond the body and outer pad toward J3, down from 0.750 mm. Confirm the local allowance with the assembler. |

The shared header courtyard has no lateral allowance beyond the spacer. Verify the stack and physical tolerances before ordering. See [board review status](README.md#review-status) for schematic and power qualification.
