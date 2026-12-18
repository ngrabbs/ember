# PAYLOAD ground prototype manufacturing files

**Quote only · hold the order.** The 2026-12-18 JLCPCB preview omitted seven required placements on each board. Keep those seven in the factory files. Do not use the partial preview for production.

The source is [the six-layer KiCad project](../../kicad/payload_compute_20261124.kicad_pro) at ember commit `0c54a84e95ef41d485b6891c16a04f8ff475eea1`. The PCB SHA-256 is `d850a3a86a089feb831af8602f81417221ceee810784b3c496344126450dafa3`. Prototype substitutions apply to this assembly variant only. The design BOM and copper remain unchanged.

## Factory inputs

| File | Purpose |
| --- | --- |
| [PAYLOAD-ground-quote.zip](PAYLOAD-ground-quote.zip) | Six copper layers, two masks, two silkscreens, outline, plated and nonplated drills, and impedance review drawing |
| [PAYLOAD-BOM.csv](PAYLOAD-BOM.csv) | 58 groups with exact requested part numbers and JLCPCB IDs. Quantities come from the designators on one board. |
| [PAYLOAD-CPL.csv](PAYLOAD-CPL.csv) | 148 placements per board, 146 top and C6/C7 bottom. KiCad absolute coordinates in mm with negative Y and rotations in degrees. |

Use all three together. Quote five boards, with Standard assembly on both sides of two. The board is 90.18 × 95.97 mm before assembly rails. Use JLC06161H-3313, nominal 1.6 mm option with actual quoted thickness 1.5384 mm ±10%, Tg155, 1 oz outer and 0.5 oz inner copper, green mask, white silkscreen, ENIG, epoxy-filled and capped vias, 0.2 mm minimum drill selection and four-wire Kelvin test. Require manual production-file confirmation. Review impedance at ±10% for CSI 95 Ω and PCIe 85 Ω against the included drawing before accepting any geometry changes.

## Assembly review

- [Sourcing.csv](Sourcing.csv) maps each design MPN to the requested prototype MPN. Counts cover both boards before attrition. Keep this reference file out of the factory upload.
- **R40 approved for ground prototypes only.** Fit Yageo RT0603BRB079K1L (C860557), 9.1 kΩ, ±0.1%, 10 ppm/K. The combined allowance over 100 K is ±0.20%, above the design allowance of ±0.15%. With the existing divider assumptions the static estimate is 4.8947–4.9888 V. Including 0.09 percentage point additional error and 60 mV transient allowance leaves about 81 mV for further drop to J3. Confirm 4.75–5.25 V at J3 during startup, operating load steps and the brief 2.64 A peak. Check low input at 6 V, then 7.2 and 8.4 V. The peak duration and source behavior still need verification. See [5 V analysis](../../FiveVolt.md).
- **Global Sourcing required.** Keep TDK C3225X7R1H106K250AC (C2181731) at C20, C21, C39 and C42. Keep the bottom-contact Amphenol SFW15R-1STE1LF (C3168538) at J4–J6. Two boards need eight capacitors and six connectors plus any supplier attrition. Confirm warehouse availability and reprice all 58 groups before ordering. The partial preview included 56 groups with 139 top and two bottom placements per board. Recheck U19 TPS22990DMLT availability.
- [Hand-install-only.csv](Hand-install-only.csv) lists J2. Preserve the plated holes and fit one ACES 50275-00471-003 per board after delivery. Check fit and pin 1 orientation unpowered. Verify pin 1 ground and pin 2 switched fan power before connecting the fan. Pins 3 and 4 are unused.
- [Stencil-reference.zip](Stencil-reference.zip) is separate from the quote upload. KiCad paste plots were filtered to remove just the two flashes each for unpopulated C51 and R53. TP1–TP3 and J2 have no paste. Check the factory stencil against this reference, including C6/C7 on the back. Verify through-hole assembly of H1/H2 separately.

## Checks and outstanding work

KiCad 10.0.0 reported zero board violations, unrouted connections and schematic mismatches both on the saved board and after a temporary refill. ERC on 18 sheets showed no active findings. The existing exclusion for the intentionally grounded U19 PG pin remains. All 148 factory placements match the exported positions, rotations and sides. Run `shasum -a 256 -c SHA256SUMS` here to check the packaged files.

Before ordering, complete manufacturing preflight, Gerber and drill overlay review, assembly orientation and fit checks, stackup and impedance confirmation, and the [board qualification checks](../../README.md#review-status) including [3.3 V and Wi-Fi margins](../../ThreeVolt.md). Keep production approval on hold until the final manufacturing files and population have been reviewed. Flight qualification is separate.
