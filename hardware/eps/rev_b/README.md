# EMBER EPS Rev B · SDRB-M3

**22 December 2026 · Ground demonstration design freeze · Fabrication on hold**

[KiCad 10 project](../kicad/eps_rev_b.kicad_pro) · [16-sheet schematic](review/eps_rev_b.pdf) · [PCB](../kicad/eps_rev_b.kicad_pcb) · [Front plot](review/TopAssembly.png) · [Rear plot](review/BottomAssembly.png)

![Component side with SDRB power at upper left, RBF switches at upper right and EMBER artwork at lower right](review/TopAssembly.png)

Both plots look down from the front. Gold marks exposed copper and blue marks stencil openings. The two-layer board uses B.Cu as the main ground pour. The rear legend reads in reverse in this view.

## Identify the frozen design

Use the complete checkout to retain the [EPS libraries](../libraries/), [local libraries](../kicad/libraries/) and [shared footprints](../../comms/kicad/lib/Ember_RF.pretty/). The [manifest](SDRB-M3.sha256) covers the 48 project files and the updated clamp footprint. Check it from the repository root.

```sh
shasum -a 256 -c hardware/eps/rev_b/SDRB-M3.sha256
```

PCB SHA-256 is `02b4c85b875de2c482cd034ff81f82b444a5026c7eca2aa657e68215ab92b4f4`. Review subsequent source changes as a new snapshot. Keep the supplier quote files separate from this source freeze.

## Power and control

The IHU sends commands on CAN A. The EPS STM32 controls two independent switches fed from `BATT_PERMITTED`. Each pair of positive contacts is one unregulated output. Keep the two outputs separate. Each load regulates its own input.

| Contacts | Net | EPS path or check |
| --- | --- | --- |
| H1.1 / H1.3 | CAN_L / CAN_H | Check bus termination and transceiver supply at startup |
| H2.25 / 26 | +5V | Shared converter output |
| H2.27 / 28 | +3V3 | Shared converter output |
| H2.29–32 | GND | Common stack return |
| H2.43 / 44 | `SDRB_POWER` | U1 PB1 → `EPS_SDRB_PWR_CMD` → [Q210 and U215](../kicad/sdrb_power.kicad_sch) → TP211 |
| H2.45 / 46 | `PAYLOAD_POWER` | U1 PB15 → `EPS_PAYLOAD_PWR_CMD` → [Q10 and U15](../kicad/payload_power_simple.kicad_sch) → TP11 |

**Firmware caution.** The controller sheet still lists PB1 as unused in a note. Its connected symbol and PCB assign U1 pin 16 to the SDRB command. PB15 is U1 pin 17. Verify both branches default off and check actual voltage at TP211 and TP11. The switches have no MCU fault or power-good readback. Firmware behavior remains to be tested.

The [electrical ICD](../../../docs/interfaces/electrical.md) includes an earlier Y24 stack. Check H2.43/44 on every board before mating. Keep RF transmit disabled, bring up SDRB first and measure its startup and settled currents before enabling the payload. Verify peak combined demand and contact sharing with the intended carrier and cameras.

## Pack and panel harnesses

| Connector | SDRB-M3 wiring |
| --- | --- |
| J4 | Bottom XT30UPB-M, sole pack power entry. Pin 1 is `GND_BMS_RAW` (−), pin 2 is `BATT_RAW` (+). Verify the keyed mate. |
| J2 | Seven-position JST GH. **Leave 1 and 3 empty.** Pin 2 is the protected series midpoint lead (`CELL1_RAW`). Use 4/5 for TS1 and 6/7 for TS2 with separate insulated sensors. Pins 5 and 7 return to `GND_BMS_RAW`. |
| J1 | Two-position JST GH. Pin 1 is the charger thermistor input and pin 2 is system GND. Use an independent sensor. |
| J7–J10 | Two-position JST PH inputs for +X, −X, +Y and −Y respectively. Pin 1 feeds `SOLAR_COMBINED`, pin 2 is GND. Check panel blocking diodes and mixed-string behavior. |
| J3 | Direct Tag-Connect SWD pads. Leave bare. |

Protect the midpoint lead at the pack. It may remain live with J4 removed. R44 has dedicated Kelvin connections. Keep the J1 and J2 returns separate in the harness and test equipment to avoid bypassing R44. Hand-fit H1, H2, J4 and J7–J10.

## Mechanical changes

The X+ guide uses two 1.80 mm non-plated holes. With the pin inserted, SW1 interrupts battery enable and SW2 interrupts solar enable. Check full travel, independent cutoff and rail decay. The pack monitor and source-side circuits can remain live. Disconnect sources before servicing.

H3–H6 use 3.20 mm plated drills with grounded 5 mm pads on the original 55 × 43 mm pattern. The shared footprint retains its historical `3mm` name. Check M3 clamp fit, screw insulation, J4 access and RBF guide clearance with inert hardware. The earlier [3D views](Models.md) and [washer study](Holder-clearance.md) predate these changes.

## Verification and remaining work

- **Electrical checks.** Konnect found no shorts on the root sheet. KiCad ERC and DRC reported zero active errors or warnings, zero open connections and zero schematic parity differences. The existing U6 SW and U7 FUSE/BTP_INT exclusions, ignored categories and [U4/U7 clearance exceptions](../kicad/eps_rev_b.kicad_dru) remain. The broader design audit recorded 16 errors and 42 warnings for engineering review.
- **Visual checks.** The 16 pages match the pre-artwork schematic render at 2480 pixels on the long edge. Both plots use the frozen Gerber and drill set, including the front artwork and DNP paste removals. The viewer warns about the G90 drill header. Check the supplier preview. Some notes use earlier designators, including U500/R503 for U4/R20 and J200 for J2.
- **Before fabrication.** Reconcile the U6 package code and U151/U161 ordering suffixes. Confirm assembly orientation, DNP treatment, U5/U6/U7/U163 stencil apertures, foil thickness and thermal pad inspection. Confirm availability before releasing the assembly.
- **Before live-pack testing.** Use current-limited sources and a 2S simulator to verify U7 configuration, current sensing, charger fault response, temperature cutoffs and startup with the MCU unpowered. Check the two inhibits, mechanical clearances and combined-load transients. This freeze grants no live-pack or fabrication approval.

[Older design notes](design-history.md) · [Rev A in Git history](https://github.com/ngrabbs/ember/tree/55591b4a1599b31d440187ffddfc464a546c7447/hardware/eps/kicad)
