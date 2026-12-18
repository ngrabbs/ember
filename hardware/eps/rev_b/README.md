# EMBER EPS Rev B · CAN A engineering model

**Ground demonstration · Design review · Fabrication on hold**

Open the [KiCad 10 project](../kicad/eps_rev_b.kicad_pro) from a full repository checkout. Keep the relative paths to [EPS libraries](../libraries/), [project libraries](../kicad/libraries/) and [shared footprints](../../comms/kicad/lib/Ember_RF.pretty/) intact. The [Rev A project](https://github.com/ngrabbs/ember/tree/55591b4a1599b31d440187ffddfc464a546c7447/hardware/eps/kicad) is available in Git history.

[H4 and H6 holder fit](Holder-clearance.md) · [3D assembly and clearance notes](Models.md) · [Component side](review/Top3D.png) · [Underside](review/Bottom3D.png)

[15-sheet schematic PDF](review/eps_rev_b.pdf) · [Routed board](../kicad/eps_rev_b.kicad_pcb) · [Front view](review/TopAssembly.png) · [Back view](review/BottomAssembly.png)

![Rev B component side with copper, mask openings, paste and legend](review/TopAssembly.png)

R24 now clears the modeled SW1 lever by 1.00 mm with both switches fixed. See the [updated placement](review/R24.png). Full travel still needs a mechanical check.

Both plots use a top-down coordinate frame. Gold shows exposed pad areas and blue shows paste. The board has two copper layers with the main ground pour on B.Cu. J4 mounts underneath. H1, H2, J4 and J7–J10 are hand-fitted through-hole connectors.

## Combined inductor trial

L2 uses the Coilank 6.8 µH part in the 5 V converter. L3 uses the Top-Flight 4.7 µH part in the solar input. See [dimensions, drawings and model limits](Models.md#model-sources-and-limits). Both use their recommended land patterns at the original centers. The larger L3 lands required a local BATT_RBF_EN bend adjustment and a shift of one SRC_FILTERED via with its adjoining traces. B.Cu remains the main ground pour. The battery holder uses [small washers and a straight-in holding tool](Holder-clearance.md) at H4 and H6.

Check L2 inductance under bias, 5 V startup, ripple and load response. Check L3 heating and fault-current margin. Begin with current-limited supplies and measure both inductor temperatures at the intended demo load. D4 and D5 retain the specified Littelfuse parts.

## Stack and power control

| Stack contacts | EPS connection | Review point |
| --- | --- | --- |
| H1.1 / H1.3 | CAN_L / CAN_H | Shared CAN A. Check bus-end termination and U13 power enable at startup. |
| H2.25 / H2.26 | +5V | Shared converter output |
| H2.27 / H2.28 | +3V3 | Shared converter output |
| H2.29–32 | GND | Check stack mating and the H2.31 return. |
| H2.45 / H2.46 | PAYLOAD_POWER | One switched, unregulated supply. The payload regulates its own rails. |

The intended command path is IHU → CAN A → EPS STM32 PB15 → payload switch. The [payload circuit](../kicad/payload_power_simple.kicad_sch) takes power from `BATT_PERMITTED` through Q10 and U15. PB15 should stay low during reset. The EPS has no U15 power-good or fault readback. Verify actual output voltage during the bench test. Firmware and command validation are separate work.

**Integration question** — The [November 24 carrier PCB](../../payload_compute/kicad/payload_compute_20261124/payload_compute_20261124.kicad_pcb) in the base revision uses H2.45 alone and leaves H2.46 unconnected. Confirm the current budget for a single contact or coordinate a two-contact carrier revision. CAN A uses H1.1 and H1.3 on both boards.

J4 is the only pack entry. The four panel inputs J7–J10 feed the solar protection path. SW1 and SW2 are intended to open together when the RBF pin is inserted. SW1 controls the battery cutoff and SW2 controls the solar eFuse. The pack monitor and source-side bias can remain energized. See [source inhibits](../kicad/rbf_inhibits.kicad_sch) and [power connectors](../kicad/power_connectors.kicad_sch).

## What to review

1. **Pack and charger** — Review R44 and the isolated BMS return, U7 configuration and recovery, the charger-to-pack fault path and battery-only startup with the STM32 unpowered. Bench validation remains open.
2. **Mechanical fit** — Check connector keying, battery holder clearance, RBF travel at X+, SWD access and assembled stack fit.
3. **Manufacturing** — Confirm outline closure in CAM, U6 exposed-pad paste and reflow, U7 fine lands, DNP stencil treatment, part availability and orientation. Supplier acceptance is pending.
4. **Drawing cleanup** — Several notes retain old designators, including U500/R503 for U4/R20 and R200/J200 for R44/J2. U4 and U5 have crowded fields. Use the connected symbols and PCB for review. The [engineering notes](design-history.md) include superseded options.

## Verification of this snapshot

- **Electrical** — KiCad 10.0.0 DRC with zone refill, all track errors and schematic parity reported zero violations, opens or parity differences. ERC has zero active errors or warnings. Three documented ERC exclusions remain for U6 SW pins 25/26 and U7 FUSE/BTP_INT connections to the raw return. Review the existing severity settings and [0.17 mm exception for six U4/U7 corner pairs](../kicad/eps_rev_b.kicad_dru).
- **Visual** — The review PDF and front/back plots are snapshots. All 15 rendered pages matched the combined trial. The updated L2 and L3 ratings appear on sheets 5 and 6. Both filled copper layers, local inductor lands and assembly views were inspected. All 11 Gerber and drill files matched the trial apart from timestamps.
- **Scope** — The broader design review still has unresolved decoupling, thermal and fault-response questions. The board has no bench qualification or manufacturing approval. No supplier upload files are included.

The root [schematic](../kicad/eps_rev_b.kicad_sch) defines the active hierarchy. The former rail protection, rail telemetry and UART sheets remain as historical files outside it.
