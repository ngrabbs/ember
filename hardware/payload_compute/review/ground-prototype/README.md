# PAYLOAD Fit 6 ground prototype manufacturing files

**Quote only · hold the order.** The previous JLCPCB preview used older copper and omitted the three camera connectors per assembly. Refresh the quote with the complete population and review final production files before ordering.

The source is the [six-layer Fit 6 project](../../kicad/payload_compute_20261124.kicad_pro). The PCB SHA-256 is `cf3d578c3b5dcf23e146c16db9238cdd761b945af07d4b3b5ef1f09ecec54b17`. The schematic, orderable parts and board outline are unchanged.

## Factory inputs

| File | Purpose |
| --- | --- |
| [PAYLOAD-ground-quote.zip](PAYLOAD-ground-quote.zip) | Six copper layers, two masks, two silkscreens, outline, plated and nonplated drills, and impedance review drawing |
| [PAYLOAD-BOM.csv](PAYLOAD-BOM.csv) | 58 groups with exact requested part numbers and JLCPCB IDs. Quantities come from the designators on one board. |
| [PAYLOAD-CPL.csv](PAYLOAD-CPL.csv) | 148 placements per board, 146 top and C6/C7 bottom. KiCad absolute coordinates in mm with negative Y and rotations in degrees. |

For a price comparison, replace only PAYLOAD-BOM.csv with [PAYLOAD-C432929-quote-only.csv](PAYLOAD-C432929-quote-only.csv). This changes C20, C21, C39 and C42 to TDK C3225X7R1H106KT000E (C432929) for pricing. Confirm reel equivalence and land patterns before assembly approval. The original BOM and Sourcing.csv retain C2181731. The camera connectors stay on both lists.

Use the Gerber ZIP, one BOM and the CPL together. Quote five boards, with Standard assembly on both sides of two. The board is 90.18 × 95.97 mm before assembly rails. Use JLC06161H-3313, nominal 1.6 mm option with actual quoted thickness 1.5384 mm ±10%, Tg155, 1 oz outer and 0.5 oz inner copper, green mask, white silkscreen, ENIG, epoxy-filled and capped vias, 0.2 mm minimum drill selection and four-wire Kelvin test. Require manual production-file confirmation. Review impedance at ±10% for CSI 95 Ω and PCIe 85 Ω against the included drawing before accepting any geometry changes.

## Assembly review

- [Sourcing.csv](Sourcing.csv) maps each design MPN to the requested prototype MPN. Counts cover both boards before attrition. Keep this reference file out of the factory upload.
- **R40 approved for ground prototypes only.** Fit Yageo RT0603BRB079K1L (C860557), 9.1 kΩ, ±0.1%, 10 ppm/K. The combined allowance over 100 K is ±0.20%, above the design allowance of ±0.15%. With the existing divider assumptions the static estimate is 4.8947–4.9888 V. Including 0.09 percentage point additional error and 60 mV transient allowance leaves about 81 mV for further drop to J3. Confirm 4.75–5.25 V at J3 during startup, operating load steps and the brief 2.64 A peak. Start at 7.2 V and check 8.4 V. Characterize undervoltage shutdown and cold restart separately. A 6 V cold start is unproven. The peak duration and source behavior still need verification. See [5 V analysis](../../FiveVolt.md).
- **Camera connectors.** Allocate six bottom-contact Amphenol SFW15R-1STE1LF (C3168538) from private inventory for J4–J6 on two boards. Check stock and attrition before pricing all 58 groups. Confirm the TDK reel and review the C20/C21 lands, which have a 1.80 mm gap and 2.70 mm width, with the assembler.
- [Hand-install-only.csv](Hand-install-only.csv) lists J2. Preserve the plated holes and fit one ACES 50275-00471-003 per board after delivery. Check fit and pin 1 orientation unpowered. Verify pin 1 ground and pin 2 switched fan power before connecting the fan. Pins 3 and 4 are unused.
- [Stencil-reference.zip](Stencil-reference.zip) is separate from the quote upload. KiCad paste plots were filtered to remove just the two flashes each for unpopulated C51 and R53. TP1–TP3 and J2 have no paste. Check the factory stencil against this reference, including C6/C7 on the back. Verify through-hole assembly of H1/H2 separately.

## Fit 6 assembly changes

![Wi-Fi clearance and Jetson grounding](clearance.png)

- J1 moved 0.50 mm right with MH7. Only J1 changes in the CPL. Check [pin 1 locations](pin1.csv) and the [orientation guide](orientation.png) against the factory placement preview. Verify the [mating hardware and clearances](../../Models.md#courtyard-review), including the reduced J1 boundary facing J3.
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

KiCad 10.0.0 reported zero board violations, unrouted connections and schematic mismatches both on the saved board and after a temporary refill. ERC on 18 sheets showed no active findings. The existing exclusion for the intentionally grounded U19 PG pin remains. All 148 factory placements match the exported positions, rotations and sides. Run `shasum -a 256 -c SHA256SUMS` here to check the packaged files.

Konnect’s JLCPCB preflight found zero issues. Fresh exports matched the Gerbers, drills and filtered paste reference. Before ordering, confirm assembly orientation, hardware fit, stackup, impedance and the [power envelope](../../README.md#review-status). For first power, keep the module out and use a current-limited dummy-load setup. Establish shutdown completion before EPS removal. Verify startup, contact drops, Wi-Fi margin, thermal behavior and discharge timing on the assembled prototype. Flight qualification is separate.
