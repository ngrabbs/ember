# PAYLOAD ground prototype manufacturing files · PR 136

**Quote only.** JLCPCB will assess the C20/C21 pads and TDK stock during job review. See the [J3 drawing, TDK checks and supplier response](Assembly-review.md). Keep both manual reviews enabled and resolve any copper concerns before approving fabrication.

## JLCPCB quote · 1 January 2027

The PAYLOAD-PR136-review preview used PAYLOAD-ground-quote.zip, uploaded as PAYLOAD-PR136-review.zip, C432929 pricing BOM and [JLCPCB placement file](PAYLOAD-JLC-CPL.csv). Five PCBs cost $122.29 and two Standard double-sided assemblies cost $290.48, for **$412.77 USD before shipping and tax**. The assembly price includes $129.30 in parts, $88.35 for feeder loading, $51.50 for setup, $16.54 for the stencil, $3.84 for SMT, $0.45 for manual placement review and $0.50 for packaging. The portal showed 7–8 days for fabrication and 3–4 days for assembly. Pricing used the default Industrial/Consumer electronics category for this ground prototype. Verify the application before ordering.

All 57 requested part numbers matched, including eight C432929 capacitors. The preview counted six J4–J6 connectors from private inventory and priced five C962990 switches for two U19 placements. No purchase was submitted.

**J3 preview corrected.** The separate JLCPCB file uses the solder pattern center for J3. Keep the native KiCad file for design reference. Check [J3 placement](J3-placement.png) against the supplier's actual placement file before approving assembly. Do not apply an additional offset.

The source is the [six-layer PR 136 project](../../kicad/payload_compute_20261124.kicad_pro). The PCB SHA-256 is `6d16bdf02604ce4e74426c24cebb3255ebfe0005f8557a9ed5e9490e5a3b0754`. The board outline and J3 geometry match Fit 6. Use the new Gerbers, drills and placement files together. U19 returns to the design part, [TI TPS22990DMLR](https://www.ti.com/product/TPS22990/part-details/TPS22990DMLR) (C962990). TI lists DMLR and DMLT as identical devices with different reel quantities.

## Changes since Fit 6

- R55 pulls the console translator input at TP3 up to 3V3_AON through 4.7 kΩ. R6, R7 and R55 share TNPW06034K70BEEA (C844460). Six fitted resistors across two boards required eight in the quote including attrition. The feeder fee stayed the same. Check idle high with no cable attached and test a 3.3 V console with the translator enabled.
- TP2 moved 0.65 mm toward U12. U9 and U23 use the [KiCad 10.0.9 TSSOP-14 footprint](https://gitlab.com/kicad/libraries/kicad-footprints/-/blob/eccfd9e53926f0d28096f0b80a9e49ecb21f19f5/Package_SO.pretty/TSSOP-14_4.4x5mm_P0.65mm.kicad_mod). The footprint origins are unchanged. The pin 1 table reflects the new pad centers. The permission, reset, wake and console routes changed. No CSI or PCIe differential track or via geometry changed.
- The J3 reference drawing and C20/C21 review request sent for Fit 6 still apply. Prior Fit 6 photos, clearance illustrations, orientation and resistance calculations are historical references. Use the current Gerbers, placement files and pin table for this revision.

## Factory inputs

| File | Purpose |
| --- | --- |
| [PAYLOAD-ground-quote.zip](PAYLOAD-ground-quote.zip) | Six copper layers, two masks, two silkscreens, outline, plated and nonplated drills, and impedance review drawing |
| [PAYLOAD-BOM.csv](PAYLOAD-BOM.csv) | 57 groups with exact requested part numbers and JLCPCB IDs. Quantities come from the designators on one board. |
| [PAYLOAD-JLC-CPL.csv](PAYLOAD-JLC-CPL.csv) | JLCPCB preview only. Changes J3 X by +4.2875 mm relative to the KiCad anchor. |
| [PAYLOAD-CPL.csv](PAYLOAD-CPL.csv) | 147 placements per board, 145 top and C6/C7 bottom. KiCad absolute coordinates in mm with negative Y and rotations in degrees. |

To reproduce the latest preview use PAYLOAD-JLC-CPL.csv and [PAYLOAD-C432929-quote-only.csv](PAYLOAD-C432929-quote-only.csv). This changes C20, C21, C39 and C42 to TDK C3225X7R1H106KT000E (C432929) for pricing. Confirm reel equivalence and land patterns before assembly approval. The original BOM and Sourcing.csv retain C2181731. The camera connectors stay on both lists.

Use the Gerber ZIP, one BOM and one matching CPL together. Quote five boards, with Standard assembly on both sides of two. The board is 90.18 × 95.97 mm before assembly rails. Use JLC06161H-3313, nominal 1.6 mm option with actual quoted thickness 1.5384 mm ±10%, Tg155, 1 oz outer and 0.5 oz inner copper, green mask, white silkscreen, ENIG, epoxy-filled and capped vias, 0.2 mm minimum drill selection and four-wire Kelvin test. Require manual production-file confirmation. Review impedance at ±10% for CSI 95 Ω and PCIe 85 Ω against the included drawing before accepting any geometry changes.

## Assembly review

- [Sourcing.csv](Sourcing.csv) maps each design MPN to the requested prototype MPN. Counts cover both boards before attrition. Keep this reference file out of the factory upload.
- **R40 approved for ground prototypes only.** Fit Yageo RT0603BRB079K1L (C860557), 9.1 kΩ, ±0.1%, 10 ppm/K. The combined allowance over 100 K is ±0.20%, above the design allowance of ±0.15%. With the existing divider assumptions the static estimate is 4.8947–4.9888 V. Including 0.09 percentage point additional error and 60 mV transient allowance leaves about 81 mV for further drop to J3. Confirm 4.75–5.25 V at J3 during startup, operating load steps and the brief 2.64 A peak. Start at 7.2 V and check 8.4 V. Characterize undervoltage shutdown and cold restart separately. A 6 V cold start is unproven. The peak duration and source behavior still need verification. See [5 V analysis](../../FiveVolt.md).
- **Camera connectors.** Allocate six bottom-contact Amphenol SFW15R-1STE1LF (C3168538) from private inventory for J4–J6 on two boards. Check stock and attrition before pricing all 57 groups.
- [Hand-install-only.csv](Hand-install-only.csv) lists H1, H2 and J2. Keep their plated holes clear. Fit two owner-supplied Samtec ESQ-126-39-G-D headers per board on top at 180°. Use [pin 1 locations](pin1.csv) to distinguish H1 and H2 and verify stack alignment before soldering. The hand list shows only the first four pins of each 52-pin header. Fit one ACES 50275-00471-003 per board after delivery. Check fit and pin 1 orientation unpowered. Verify pin 1 ground and pin 2 switched fan power before connecting the fan. Pins 3 and 4 are unused.
- [Stencil-reference.zip](Stencil-reference.zip) is separate from the quote upload. KiCad paste plots were filtered to remove just the two flashes each for unpopulated C51 and R53. TP1–TP3 and J2 have no paste. Check the factory stencil against this reference, including C6/C7 on the back. Exclude H1 and H2 from factory assembly.

## Fit 6 assembly changes

![Wi-Fi clearance and Jetson grounding](clearance.png)

- J1 moved 0.50 mm right with MH7. J1 was the only placement moved by Fit 6. H1 and H2 keep their board positions and are omitted from the factory CPL. Check [pin 1 locations](pin1.csv) and the [orientation guide](orientation.png) against the factory placement preview. Verify the [mating hardware and clearances](../../Models.md#courtyard-review), including the reduced J1 boundary facing J3.
- MH5 and MH6 now have 2.70 mm plated holes on 4.40 mm GND pads with 4.50 mm mask openings. Both bond directly to both ground planes. Keep the seats and bores clear of solder. The board has 626 plated holes including 512 vias, plus five nonplated holes.
- U19 pad 11 is VIN on 3V3_AON. Two rounded 1.038 × 1.148 mm apertures give 83.26% reference paste area. Confirm actual stencil volume and wetting for [U19](https://www.ti.com/lit/ds/symlink/tps22990.pdf#page=33), [U18](https://www.ti.com/lit/ds/symlink/tps543620.pdf#page=48) and U6. No via drill overlaps paste. U4 now has 0.120 mm mask webs. Confirm mask registration and review thin legend and polarity markings after clipping.
- PCIe RX and REFCLK now each have 0.127 mm of between-via mismatch. The longest PCIe and CSI conductors measure 54.009 and 93.285 mm respectively in plan view. All 48 high-speed transitions have a ground stitch within 0.646 mm. Review the revised [impedance callouts](Impedance-review.jpg) with the fabricator. These geometry checks do not establish channel performance.

## PCIe coupling capacitor cutouts

Each 0.56 × 0.62 mm bottom pad has a 0.66 × 0.72 mm rounded opening on the adjacent In4.Cu plane. This applies the [NVIDIA PCIe guidance on page 39](https://forums.developer.nvidia.com/uploads/short-url/eUgfZtVGkZ3B8V26oSSEbS3rZHL.pdf#page=48) as 0.10 mm added to each overall dimension. The exported plane remains connected with a 0.30 mm minimum bridge between openings. All 245 ground via centers remain covered. Recheck the openings if either capacitor moves.

## Fit 6 resistance comparison

The outer pour and carrier plane meshes compare the [previous Gerbers](https://github.com/ngrabbs/ember/tree/70e02da/hardware/payload_compute/review/ground-prototype) and Fit 6 on identical grids. Assumed 80 °C, 30 µm outer copper, 15 µm inner. U6 supplies 1 A. The inner case includes 0.6 A reserve and 0.3 A per camera. All values are modeled mV drop.

| Path | Merged | Fit 6 |
|---|---:|---:|
| U6 output to J1.72/74, current shared equally across four pins | 1.246 | 1.168 |
| U6 output to J1.2/4, equal sharing | 7.407 | 7.454 |
| U6 output to J1.2/4 carrying all 1 A | 14.025 | 14.064 |
| In3 carrier to U6 | 28.002 | 28.001 |
| In3 carrier to J5, largest increase | 35.261 | 35.344 |

Use these as changes only. The outer model distributes current over the actual exported contact shapes on a 0.0125 mm grid. The inner model uses a 0.10 mm grid. The older [margin model](../../ThreeVolt.md) used different contact approximations and resolution. Preserve its conservative loss allowance and verify both feeds against local ground under load. Rail transients, battery limits, contact loss and thermal behavior remain open.

## Checks and outstanding work

KiCad 10.0.0 with the official 10.0.9 Package_SO library (commit eccfd9e5) reported zero board violations, unrouted connections and schematic mismatches both on the saved board and after a temporary refill. The original 10.0.0 Package_SO library reports two footprint mismatches on U9 and U23. No checks were suppressed to remove them. ERC on 18 sheets showed no active findings. The existing exclusion for the intentionally grounded U19 PG pin remains. All 147 native CPL placements match the exported positions, rotations and sides. The JLCPCB preview file differs only in the J3 X reference. Run `shasum -a 256 -c SHA256SUMS` here to check the packaged files.

The older Fit 6 preflight covers the preceding design. This package uses fresh KiCad exports with C51 and R53 removed from the paste reference. Before ordering, confirm assembly orientation, hardware fit, stackup, impedance and the [power envelope](../../README.md#review-status). For first power, keep the module out and use a current-limited dummy-load setup. Establish shutdown completion before EPS removal. Verify startup, contact drops, Wi-Fi margin, thermal behavior and discharge timing on the assembled prototype. Flight qualification is separate.
