# EMBER electrical interface control document

**ICD-E · Draft 0.2 · 20 December 2026 · Ground engineering model**

[Contact and decision workbook](EMBER-Electrical-ICD-v0.2.xlsx) · [Open decisions](#open-decisions) · [Sign-off](#d13-revision-acceptance-and-sign-off) · [Verification record](#verification-record) · [Hardware index](../../hardware/README.md)

**Integration hold.** [D06](#d06-payload-carrier-qualification) proposes the Fit 6 carrier from [PR #126](https://github.com/ngrabbs/ember/pull/126) for ground qualification. The PR #114 results remain historical. Its CAN A paths and both [D05 power contacts](#d05-switched-payload-contacts) are routed. Hold fabrication for the 5 V review, stack fit and final revision checks. Resolve D01–D13 for the intended assembly before claiming compatibility.

This draft records design choices for review. No row has as-built verification or team sign-off. Keep the controlled definition in this document and collect endpoint agreement and independent evidence reviews in the workbook. See [D13](#d13-revision-acceptance-and-sign-off) for the conditions to issue 0.3.

## Applicability

| Board | Design used | Relevant sheets or parts |
|---|---|---|
| Electrical power system (EPS) | [Rev B CAN A](../../hardware/eps/rev_b/README.md) · [project](../../hardware/eps/kicad/eps_rev_b.kicad_pro) | Controller, CAN interfaces and branch power, physical stack, commanded supply, power connectors and source inhibits. Fabrication remains on hold. |
| Internal housekeeping unit (IHU) | [Engineering A](https://github.com/ngrabbs/ember/blob/e05656f317642483a16f9b01b68eccd311dfa0d8/hardware/ihu/README.md) · [PR #117](https://github.com/ngrabbs/ember/pull/117) merged at [`e05656f`](https://github.com/ngrabbs/ember/commit/e05656f317642483a16f9b01b68eccd311dfa0d8) | Dual STM32G0B1 derived from LC3103. The [KiCad project](https://github.com/ngrabbs/ember/blob/e05656f317642483a16f9b01b68eccd311dfa0d8/hardware/ihu/kicad/stm32g0b1-dev-board.kicad_pro) uses two instances of `node.kicad_sch`. The merged project matches the reviewed files. Independent reproduction remains open. |
| UHF communications | [Y24 with original RP2040 Pico](../../hardware/comms/releases/Y24-order-record.md) · [project](../../hardware/comms/kicad/transceiver.kicad_pro) | Single J9 UHF port. See [D09](#d09-radio-implementation-and-rf-startup) for assembly checks and the receive-only startup requirement. |
| Payload | [Fit 6 · PR #126 at `462815a`](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/review/ground-prototype/README.md) · [project](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/kicad/payload_compute_20261124.kicad_pro) | Proposed six-layer ground article. Native Jetson CAN A, H2.45/46 switched input and local converters. Quote only. See [D13](#configuration-and-holds-at-this-review) for the controlled PCB hash and review holds. |
| Photovoltaic (PV) panel | [Rev D recovery](../../hardware/pv_panel/archive/rev_d/README.md) · [project](../../hardware/pv_panel/archive/rev_d/pv_panel.kicad_pro) | P1, four series modules, CR1–CR5 and D1. |

**EPS revision boundary.** The Y24 stack table, workbook, drawings and D10 harness below describe the [earlier EPS](https://github.com/ngrabbs/ember/tree/1d5243a35c7bc9a1761b434bce30033807832f85/hardware/eps/kicad). For the [SDRB-M3 ground model](../../hardware/eps/rev_b/README.md), H2.43/44 carry switched `SDRB_POWER` and J2.1/3 must remain empty. The SDRB replaces Y24 in that configuration. Verify mating boards and update the controlled stack definition before integration.

**Solar panel variants.** The Rev D rows and calculations in this draft describe the archived four-module baseline. The [ground demonstration panel set](../../hardware/pv_panel/README.md) uses [Rev E](../../hardware/pv_panel/kicad/rev_e/README.md) on +Y (J9) with three modules and RBF access, and [Rev E.1](../../hardware/pv_panel/kicad/rev_e1/README.md) on +X, −X and −Y (J7, J8 and J10). Both retain the SRC-01 pin map and use CR1 as the sole blocker. Confirm the installed access face and mixed-string behavior under D10.

The RP2040 Feather, EPS Rev A charger reader, Pi camera rig, optional Walter bench and experimental S-band board are separate configurations. In particular, the bench I²C address `0x68` does not provide a path to Rev B through the stack. A successful bench exchange does not verify this assembly.

## Stack contacts

Read **H1.1** as connector H1, physical pad 1 on each PCB. Use the PCB pad numbers, including on cable drawings. All four designs specify Samtec ESQ-126-39-G-D, two 2 × 26 through headers on 2.54 mm pitch. The IHU assembly guide puts H1 inboard and H2 at the edge with sockets up and tails below. Confirm pin 1 and mating face on **each** physical board. The following view is normalized to the socket side, with H1.1 on the lower left. A tail-side view reverses handedness.

```text
Edge     H2   2   4   6   …   26  28  30  32   …   46   …   52
              1   3   5   …   25  27  29  31   …   45   …   51
         H1   2   4   6   …   26  28  30  32   …   46   …   52
Inboard       1   3   5   …   25  27  29  31   …   45   …   51
```

**NC** means no local circuit tap. A fitted stack-through contact can still carry voltage through that board. A shared net on two pads means that PCB joins them. Keep aliases as drawn. The mapping below does not authorize a net rename, connector flip, new tie or reuse of an unassigned pin.

| Contact | EPS B | IHU A | UHF | Payload Fit 6 | Function |
|---|---|---|---|---|---|
| H1.1 | `CAN_L` | `/CAN_A_L` | `CAN_A_N` | `CAN_A_N` | CAN A low |
| H1.3 | `CAN_H` | `/CAN_A_H` | `CAN_A_P` | `CAN_A_P` | CAN A high |
| H1.2 | NC | `/CAN_B_L` | `CAN_B_N` | NC | CAN B low, partial |
| H1.4 | NC | `/CAN_B_H` | `CAN_B_P` | NC | CAN B high, partial |
| H1.5–52 | NC | NC | NC | NC | No stack allocation |
| H2.1–24 | NC | NC | NC | NC | No stack allocation |
| H2.25–26 | `+5V` | `+5V` | `+5V_CON` | NC | EPS → IHU and radio |
| H2.27–28 | `+3V3` | NC | `+3V3` | NC | EPS → radio |
| H2.29–32 | `GND` | `GND` | `GND` | `GND` | Common return including H2.31 |
| H2.33–42 | NC | NC | NC | NC | No stack allocation |
| H2.43–44 | NC on earlier EPS, `SDRB_POWER` on SDRB-M3 | NC | NC | NC | Verify pass-through on all boards. Keep these contacts separate from H2.45/46. |
| H2.45 | `PAYLOAD_POWER` | NC | `/Connectors/VBAT` | `MAIN_STACK_IN_POS` | Switched unregulated input |
| H2.46 | `PAYLOAD_POWER` | NC | `/Connectors/VBAT` | `MAIN_STACK_IN_POS` | Second contact on the same switched input |
| H2.47–52 | NC | NC | NC | NC | No stack allocation |

The workbook expands these ranges into 104 rows. **H2.31 is ground on all four boards.** Resolve the analog-return question in the [EPS review](../../hardware/eps/rev_b/README.md) before mating a different revision. H1.41/43, H1.49/50, H1.51/52 and H2.47–50 carry no I²C, alert, enable, fault, sleep or alternative CAN pair in this set.

### D01 stack configuration and interconnect

**18 December 2026 · Ground design intent adopted.** Looking from the antenna toward the base, use the Y24 radio with original Pico, Engineering A dual STM32 IHU from [PR #117](https://github.com/ngrabbs/ember/pull/117), Rev B EPS and routed Jetson carrier from [PR #116](https://github.com/ngrabbs/ember/pull/116). Start with three boards. Add the fourth on its own support for electrical tests. Qualify the compact 1U arrangement separately. The three configurations below use the [same pad numbers](#stack-contacts).

| Position or joint | Assembly target | Control point |
| --- | --- | --- |
| Antenna end · Y24 | H1 inboard, H2 at the edge. Socket openings face the antenna and tails face the base on all boards. | Check pin 1 at both ends of both strips. Verify radio JP1 through R5 and retain the D09 RF inhibit. |
| Radio → IHU | Direct stack, nominal **17.40 mm** between PCB top faces. | Leave IHU JP1 and JP2 open. Start A on JP3. Fit JP4 for B after the D04 silent-start check. |
| IHU → EPS | Direct stack, nominal **17.40 mm** between PCB top faces. | H2.25/26 feed the IHU. H2.27/28 pass through to the radio. Never tie either local IHU 3.3 V rail to the stack. |
| EPS → carrier | EPS tails face the adapter or retained bridge. The carrier receives the mating pins in its top sockets. | Use one lower interconnect at a time. Keep the carrier supported independent of the connectors. Preserve all four return contacts. |

Use long-tail `ESQ-126-39-G-D` strips on the upper three boards. The 18 December **EMBER-1U** study places PCB tops at −35.8057, −53.2057 and −70.6057 mm. The modeled upper engagement is about **5.84 mm**. The [Samtec ESQ catalog](https://suddendocs.samtec.com/catalog_english/esq_th.pdf) lists 3.68–6.35 mm insertion. The nominal upper margin to maximum insertion is only **0.51 mm**. Confirm the exact tail/socket pairing, board thickness, solder buildup, parallelism and tolerance at both ends of each strip before selecting standoffs. The 17.40 mm pitch includes PCB thickness.

#### Three-board bring-up and four-board bench

1. **Three boards.** No lower extension. Fit a removable 120 Ω plug across EPS H1.1 and H1.3. Insulate adjacent and unused tails. Leave EPS R13 unpopulated and the radio end terminated. Check [D03](#d03-can-a-topology-and-timing) before enabling the bus.
2. **Four boards on the bench.** Use a short, keyed, strain-relieved eight-conductor adapter to the independently supported carrier. Use insulated socket contacts at the EPS tails and mating pins at the carrier sockets. Index the two H1/H2 positions together at each end, block reversal and a one-row or one-column offset, and mark H1, H2 and pin 1. Draw each mating face and its wire side. Match pad number to pad number even when the face views are mirrored.
3. **Changeover.** Isolate all sources and verify discharge before mating or moving the plug. Check the detached adapter first. Verify the carrier path to R53 and U22, remove the EPS plug and terminate at carrier R53. Keep the passive termination when the carrier is off but connected. Restore the EPS plug only after removing the extension. Expect about 60 Ω across CAN A with both ends fitted and power removed. Verify each end separately.

| EPS tail → carrier socket | Conductors | Bench adapter requirement |
| --- | ---: | --- |
| H1.1 → H1.1 and H1.3 → H1.3 | 2 | CAN A low and high respectively. One nominal 120 Ω twisted pair in the trunk. Preserve polarity to U22.6 and U22.7. No stub or additional termination. |
| H2.29 → H2.29 through H2.32 → H2.32 | 4 | Four separate GND paths, including H2.31. Keep return paths close to the associated loads. No battery-sense, chassis or fastener substitution. |
| H2.45 → H2.45 and H2.46 → H2.46 | 2 | Separate, similar-resistance switched feeds. No splice or tie inside the adapter. Both ends already join the positives. Apply [D05](#d05-switched-payload-contacts). |
| All other positions | 0 | Omit the other **96** paths, including CAN B and H2.25–28. Insulate unused live contacts. No discrete H1.50 permission. |

**Separate BQ-06 fixture.** The eight-conductor adapter above is for the normal EPS-fed configuration. Check all eight paths detached. For the [independently supplied carrier trial](engineering-a/bench.md#bq-06--fit-6-and-simulated-shutdown), require a separately reviewed CAN A and reference-only connection. Omit and insulate **both** H2.45 and H2.46 across that boundary. Retain H1.1/3 and all four H2.29–32 returns. Verify isolation and monitor TP11 for backfeed. No EPS switching or full-stack power-path acceptance is authorized.

Record actual length, mating hardware, contact finish, conductor size, current and voltage-drop budget, insulation, retention and routing on the released harness drawing. Choose these from the qualified load and mechanical envelope. The analyzer stub guideline in D03 is separate from the carrier trunk length.

#### Retained bridge for the 1U fit trial

The earlier **EMBER-1U/Payload-fit** study used the November carrier (PCB SHA-256 prefix `fb14cae307f2`), proxy sockets and a different assembly state. Its H2.45-only note is obsolete. Use both contacts on the [routed carrier](#d11-payload-assembly-and-operating-power) (`d850a3a86a08`). Refresh the EPS, battery hardware, populated radio, module, fan, cooler and ribbon envelopes before approving clearances.

| Fit case | Interpretation |
| --- | --- |
| Original 32.826 mm EPS-to-carrier top-face pitch | The EPS tails stop about 9.59 mm short of the carrier socket mouths. Full-length carrier tails intersect the modeled base by about 1.39 mm. Direct mating fails in this study. |
| Retained extension | Mechanically locate and insulate two additional `ESQ-126-39-G-D` strips, sockets facing EPS. Pass **all 104** positions straight through individually. No common copper, added load or termination. Inactive signals and live rails can reach untapped pads. Check every position. |
| Short-tail carrier trial | Evaluate factory `ESQ-126-37-G-D` on the last board only. Its nominal 2.29 mm tail replaces the 12.19 mm tail in the fit trial. Verify holes, solder protrusion, base clearance and the actual sample. The current PCB definition remains −39. No part substitution or trimming is released. |
| Experimental 4.00 mm carrier drop and 1.00 mm holder relief | A centered extension at two 18.413 mm pitches gives about 4.83 mm insertion per joint. The modeled spacer clears the nearest cell by just 0.38 mm. A 1.20 mm axial shift reduces one engagement to 3.63 mm. Loose strips are for unpowered fit trials only. |

Use inert pack substitutes for the fit test. Check insulation, retention under movement, tolerance extremes, cell sleeve and holder clearance, cooler and module seating, J4 access, RBF travel, fastener access and cable exits. Hold the boards and extension against axial travel without relying on mating friction. Final lower pitch, retention, connector selection, standoffs and any holder modification remain open. Keep the D06 fabrication hold and D11 cooling requirements.

#### Engineering A source publication

**Merged source, 19 December 2026.** [PR #117](https://github.com/ngrabbs/ember/pull/117) added the Engineering A IHU to `main`. Use the [IHU assembly guide](https://github.com/ngrabbs/ember/blob/e05656f317642483a16f9b01b68eccd311dfa0d8/hardware/ihu/kicad/README.md) and [15 project files](https://github.com/ngrabbs/ember/tree/e05656f317642483a16f9b01b68eccd311dfa0d8/hardware/ihu/kicad) at [`e05656f`](https://github.com/ngrabbs/ember/commit/e05656f317642483a16f9b01b68eccd311dfa0d8). The project directory has the same Git tree (`f96a95e8895639dc0dbc74868a0033645d1254fe`) as the reviewed PR head. Use the merge commit for reproduction.

| Files | Publication check |
| --- | --- |
| `stm32g0b1-dev-board.kicad_pro`, matching `.kicad_sch` and `.kicad_pcb`, `node.kicad_sch` | Open the root in KiCad 10 and check both node instances, JP1–JP4 and the two independent local supplies. |
| `LC3103.kicad_sym`, `sym-lib-table`, `fp-lib-table` and all three footprints in `lib/Ember_Stack.pretty/` | Resolve library tables relative to the project. Include H1, H2 and the plated mounting hole. Keep the tracked [Samtec STEP model](../../hardware/comms/kicad/lib/3dmodels/ESQ-126-39-G-D.step) at its shared path. Record stock KiCad library versions. |
| `README.md`, `verified-contacts.csv`, `upstream.sha256`, `CONTRIBUTORS.txt`, `LICENSE.txt` | Retain the LibreCube LC3103 origin, modification notes, attribution and CERN-OHL-W-2.0 text. The hashes describe the upstream inputs. Identify the published derivative by its own commit. The CSV compares IHU, EPS and radio. Use *Stack contacts* for the carrier. |

**Local recheck, 19 December.** KiCad 10.0.0 resolved both node instances from a clean export of `e05656f`. All 382 named pin assignments agreed between schematic XML and PCB GenCAD. The merge preserved all pin assignments and net names, including FAULT and S. All 104 stack contacts retained their positions and assignments. Root ERC and both saved-board and refilled-zone DRC reported zero findings, opens or parity differences. The inherited A4 layout and incomplete component fields still need presentation review. Independent reproduction remains open.

#### D01 acceptance evidence

These checks apply the D13 separation between agreement and verification.

- **For 0.3 design agreement.** Have a second person check out `e05656f` in a clean copy and repeat the [export and review checks](#verification-record). Compare all 104 pad positions, orientation, aliases and local NCs across four boards. Reconcile both interconnect maps, mounting datums, connector faces, keying and populations. Repeat affected checks if the source tree changes. Record the complete input revisions, controlled drawings, reviewer, date, reports and unresolved holds under [D13](#d13-revision-acceptance-and-sign-off). A successful local copy alone leaves this gate open.
- **For physical verification.** Test the interconnect detached at both ends. Check continuity only on intended paths, isolation against every other position, and no shorts to hardware. Test each positive and return independently before the board ties can mask an open. Verify seated clearances and retention. With power isolated, repeat the end-to-end check against the expected board ties and D03 termination. Use *Interconnect* for individual results and *Stack checks* for assembly evidence. Apply D05 dummy-load and D06–D08 power gates before live payload operation. Recheck whenever the hardware, pin map or mating arrangement changes.

## Power distribution

All three feeds return through H2.29–32. Record limits at the sending connector and the receiving load. The EPS sheet targets of 2 A steady per regulated converter are **design targets for the shared rails**. See [D02](#d02-regulated-rail-allocations) for provisional allocations. Simultaneous full output and connector derating remain unverified. Keep board-local 3.3 V and 5 V rails separate from stack rails. Use the workbook’s **Power limits** tab to record agreed voltage ranges, continuous and peak current, pulse duration and evidence per interface. Blank fields are unresolved.

| ID | Source → load | Electrical contract | Evidence still required |
|---|---|---|---|
| PWR-01 | EPS → IHU | EPS U4 through R20 supplies H2.25/26 at nominal 5 V. IHU JP3 feeds node A (`PWR_A`, U5), JP4 feeds node B (`PWR_B`, U1). Both links start open on the bare PCB. Each regulator produces a separate local 3.3 V rail. | D02, D04. Record installed straps, node count, regulator dissipation, boot current, brownout and debug-power isolation. No local tap on H2.27/28. |
| PWR-02 | EPS → payload | `BATT_PERMITTED` → Q10 → U15 → TP11 and H2.45/46. Both carrier pads feed local 3.3 V (U8) and 5 V (U18) through `MAIN_STACK_IN_POS`. The carrier's `3V3_AON` is downstream of the EPS switch. | D05–D07. Establish the allowed input range, surge, sustained and peak current, leakage, reverse energy, discharge time and remaining voltage at the load. |
| PWR-03 | EPS → radio | H2.25/26 → `+5V_CON` → U15 → local `+5V`. EPS U3 supplies `+3V3` on H2.27/28. The radio needs both rails. Its `VBAT` net joins **only** H2.45 and H2.46 in the PCB export. No battery monitor is present on that net. | D02, D09. Check D02 limits, ramp order, drop and power-off with CAN traffic and RF muted or qualified RX only. Defer TX peaks until separate D09 release. |

**Payload switch.** EPS U1 pin 17 (PB15) drives `EPS_PAYLOAD_PWR_CMD` through R88 (1 kΩ) to U15 pin 12, with R89 (20 kΩ) to ground. Hold PB15 low through reset. The circuit is intended to latch off on an overcurrent fault. U15 PGOOD, FLT and IMON have no readback connection. A successful command establishes neither voltage at TP11 nor a running payload. The [switch note](../../hardware/eps/kicad/payload_power_simple.kicad_sch) quotes a 4.185–4.815 A test-point current limit. **Operating limits remain open under D05.**

### D02 regulated rail allocations

**18 December 2026 · Provisional design allocations accepted for bench planning.** The continuous values below are load budgets. They do not establish measured demand, an eFuse setting or available current for an additional load. The voltage and ripple limits below are also provisional. D02 remains open for transient limits and physical verification.

| Rail | IHU | UHF radio | EPS local reserve | Allocated at converter | Through H2 |
|---|---:|---:|---:|---:|---:|
| 5 V | 100 mA | 400 mA | — | 500 mA | 500 mA on 25/26 |
| 3.3 V | — | 150 mA | 350 mA | 500 mA | 150 mA on 27/28 |

- **PWR-01.** The 100 mA covers both fitted IHU nodes together, including local regulation, indicators and CAN activity. Check JP3 and JP4 separately and sum them. Each node makes its own 3.3 V. The IHU draws no current from the stack 3.3 V rail by design.
- **PWR-03.** Include the radio controller configuration, CAN, clock and RF bias in the appropriate rail totals. U15 feeds local 5 V. The [TX amplifier](../../hardware/comms/kicad/TX_Chain.kicad_sch) and [RX amplifier](../../hardware/comms/kicad/RX_Chain.kicad_sch) receive DC through L15 and L16 respectively. Muting RF drive leaves both bias feeds connected. Verify this on the fitted radio.
- **EPS local.** The 350 mA covers supervision, the switched CAN branch and the primary side of the isolated BMS supply. Only the radio's 150 mA crosses H2.27/28. Account for local loads when checking the converter. The switched payload feed and its downstream regulators are outside D02.

At nominal voltage these allocations total **4.15 W** at the converters (2.50 W + 1.65 W), of which **2.995 W** crosses the stack. Each rail retains a **2 A development target**. The difference of 1.5 A per rail is unallocated and unqualified. Test combined loading, minimum source voltage, contact losses and thermal behavior before expanding the budget.

**Energy check.** At 5 V the [ADL5602](https://www.analog.com/media/en/technical-documentation/data-sheets/ADL5602.pdf#page=5) and [PSA4-5043+](https://www.minicircuits.com/pdfs/PSA4-5043%2B.pdf) typical currents of 89 and 58 mA imply about 735 mW together while biased. This is almost the entire [736 mW low-harvest case](../../analysis/power/README.md) before distribution losses. Measure boot, muted operation and qualified receive-only operation separately. Defer TX measurements until a separate D09 release. Use measured mode durations and power for orbital energy analysis. The [200 mW placeholder](../../analysis/power/power_budget.py) cannot represent continuous operation with this bias assumption.

#### Voltage and ripple acceptance

The following provisional limits apply to the ground engineering stack. Measure at the named points using the local return. Measure both ends simultaneously under the same load.

| Feed | EPS connector in steady operation | At the load after startup | Low-end drop allowance | EPS ripple at 20 MHz bandwidth |
|---|---:|---:|---:|---:|
| 5 V | 4.85–5.15 V | 4.75–5.25 V | 100 mV | ≤100 mV peak-to-peak |
| 3.3 V | 3.20–3.40 V | 3.135–3.465 V | 65 mV | ≤66 mV peak-to-peak |

Measure steady ripple at the EPS connector with AC coupling, 20 MHz bandwidth and a short ground connection. Verify absolute limits with a DC-coupled capture. Load limits include ripple and load steps. The drop allowance is the difference between the two lower bounds, including the return path. Ripple, droop and path loss must fit inside the same voltage window. Check 5 V at both fitted IHU regulator inputs and the radio input and local 5 V rail after U15. Check 3.3 V at the radio supply. The older radio 4.5 V component check is insufficient for this system acceptance test. Capture startup, shutdown and brownout separately.

The [5 V study](../../hardware/eps/design/rev_b_5v_recovery_design.md) estimates 4.992 V nominal after the shunt. For 3.3 V the [LMR51635 reference](https://www.ti.com/lit/ds/symlink/lmr51635.pdf#page=5) and R14/R15 give 0.8 × (1 + 31.6/10.2) ≈ 3.278 V. Verify both converters at the connector across the intended input and load range.

**Startup screening.** Both converters start locally. Keep the payload off and RF drive muted while the rails rise. Check the radio’s delayed 5 V path separately from stack 5 V and 3.3 V. There is no stack power-good signal. The [Rev B study](../../hardware/eps/design/rev_b_5v_recovery_closure.md) proposes at most 100 µF directly attached to 5 V beyond the EPS bank and 0.5 A of unavoidable startup load. The direct nominal 5 V capacitor sum is 31.1 µF (IHU C1/C6 plus radio C68/C70/C117). The radio adds about 69.7 µF behind U15, with C116 setting its ramp. The [LM73100 slew relation](https://www.ti.com/lit/ds/symlink/lm7310.pdf#page=19) gives about 25 ms for a 5 V rise with 10 nF. Confirm actual inrush, prebias and rail order. These estimates do not set allowed peak current.

**Still to qualify.** Record current versus time at each feed, including cold start, CAN traffic with RF muted or in qualified receive-only mode, low-input recovery and source change. **Defer simultaneous CAN and RF TX tests until a separate [D09 release](#d09-radio-implementation-and-rf-startup).** Label any dummy-load result as simulated electrical demand. It cannot qualify radio TX. Measure the EPS outputs and receiving rails simultaneously against their own returns. Check reset, local regulator temperature, partial-power backfeed, and the fitted contacts without assuming equal current sharing. Archive waveforms and configuration IDs with the D02 review. Keep the peak-current, duration and test-result fields open until reviewed.

### D05 switched payload contacts

**18 December 2026 · Two positive contacts selected and routed on PR #114.** Carry H2.45 and H2.46 pin-for-pin through the EPS-to-carrier interconnect. Connect both carrier pads to `MAIN_STACK_IN_POS` with short, similar-resistance paths to the common input copper feeding U8 and U18. Retain H2.29–32 as stack GND. Both positives share one switch, one current limit and one fault domain.

**Revision difference.** At `f9da935`, H2.45 was the sole carrier input and H2.46 was NC. The [routed stack sheet](https://github.com/ngrabbs/ember/blob/ce25a5aa72e3212c89fae6219932fde308b46fa6/hardware/payload_compute/kicad/payload_compute_20261124/p02_stack_and_bench_connectors.kicad_sch) and matching PCB at `ce25a5a` join both contacts. Fit 6 preserves both connections in the contact table. The radio also joins the two pins upstream. Check each conductor separately before assembly.

**Why two.** For two identical positive paths in parallel at the same total current, the voltage drop and total resistive heating in those paths both halve. Actual sharing depends on copper, seating, contact resistance and temperature. A poor joint can put most of the current through the other path without tripping U15. [Samtec’s 5.7 A per pin figure](https://suddendocs.samtec.com/catalog_english/esq_th.pdf) applies to ESQ/TSW with two pins powered. The [low-insertion-force report](https://suddendocs.samtec.com/testreports/230850_report_rev_1_qua.pdf) uses a different mating pair from the proposed stack. Qualify the complete assembled path before assigning a continuous or peak current.

#### Payload current estimates

The [carrier 5 V converter sheet](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/kicad/p25_main_power_regulation.kicad_sch) uses a 7 W module example with a 20% allowance and a 0.36 A fan. Both bucks draw from the switched feed. The earlier [payload budget](../../hardware/payload_compute/design/power_budget.md) includes estimated camera, control and optional peripheral loads for a different carrier. Use its whole-board cases for comparison only. The [sizing study](../../hardware/payload_compute/design/power_component_sizing.md) uses 85% aggregate efficiency and 20% load allowance for the conservative case. Apply that allowance once.

At **6.0 V at the carrier**, input current equals total regulated load times (1 + allowance), divided by efficiency and carrier voltage. The last column assumes ideal sharing for the conservative case. In **Payload feed**, missing or invalid load, allowance, efficiency or voltage leaves all currents blank. A missing or invalid H2.45 share leaves the total available and both contact currents blank. Enter numeric zero for a known zero.

| Planning case | Regulated load | 90%, no allowance | 85%, +20% load | Ideal per contact at 85%, +20% |
|---|---:|---:|---:|---:|
| 7 W module, lab with Wi-Fi and fan | 14.075 W | 2.61 A | 3.31 A | 1.66 A |
| 15 W module, no Wi-Fi or fan | 18.075 W | 3.35 A | 4.25 A | 2.13 A |
| 15 W module, lab with Wi-Fi and fan | 22.075 W | 4.09 A | 5.19 A | 2.60 A |

**Switch margin.** EPS R90 is 4.02 kΩ. [TI specifies U15’s overload limit](https://www.ti.com/lit/ds/symlink/tps2663.pdf#page=7) as 4.185–4.815 A with 1 V across the device. The 4.25 A case overlaps that range and 5.19 A exceeds it. U15 still carries the full input current with two contacts. Start qualification with the 7 W profile. Higher-power operation remains unqualified. These estimates exclude startup peaks.

**Low-voltage boundary.** R84/R85 (41.2 kΩ / 10 kΩ) and [U15’s typical UVLO thresholds](https://www.ti.com/lit/ds/symlink/tps2663.pdf#page=6) give about 6.14 V rising and 5.74 V falling at `BATT_PERMITTED`. The 6.0 V calculation at the load does not guarantee startup from a 6.0 V source. Check the upstream voltage, switch loss and loaded carrier voltage separately. The [earlier feed study](../../hardware/eps/design/rev_b_managed_payload_feed.md) assumed additional source qualification and a 130 mΩ total path budget. Those conditions remain unverified on this build.

**Evidence to close D05.** With D06, confirm continuity from each carrier pad to both converters. Check each isolated bridge conductor and the return contacts before mating. A continuity check across the assembled bus can miss an open contact because both ends join the pins. Record current in each leg and connector temperature rise. Measure TP11 and the carrier input simultaneously against their respective local grounds. Include the radio tie, fitted bridge, cold start, inrush, load steps, minimum input, unequal sharing, shutdown decay and reverse feed. Keep the allowable voltage, continuous and peak currents and pulse duration open until reviewed.

## CAN and control

**BUS-01** is one shared, bidirectional CAN A network. The [D03 bench plan](#d03-can-a-topology-and-timing) defines provisional termination and timing. The September SpaceCAN example did not assign a wire protocol.

| Board | CAN A electrical path | Termination option |
|---|---|---|
| EPS | STM32 → U2 TCAN3413DR, pin 6 L / 7 H. U1 PB9 drives `EPS_CAN_A_STB` with R8 pull-up. U12 inverts it for the U13 power switch. | R13, 120 Ω, marked do not populate (DNP). |
| IHU | Node A U6 → U7 and node B U2 → U3, both TCAN337GDR. Pin 6 L / 7 H on each. Two powered nodes present two independent CAN interfaces on the same pair. | JP1 in series with R43, 120 Ω. One termination option for the board. |
| Radio | U1 MCP25625, pin 3 L / 4 H. Local SPI connects the controller to the Pico. | JP1 with R5, 120 Ω. PCB path present. Schematic export discrepancy requires D09. |
| Payload | J3.145 TX and J3.143 RX ↔ U22 TCAN334GDR, pin 6 L / 7 H. U22 runs from switched `3V3_CARRIER`. | R53, 120 Ω DNP in the design. Fit only for the carrier end of the trunk. |

**CAN B is inactive.** Only the two IHU processors and the radio connect to this pair. See [D04](#d04-dual-ihu-command-authority) for roles, startup and the radio dependency.

### D03 CAN A topology and timing

**18 December 2026 · Provisional bench configuration accepted.** Use one linear trunk in the modeled order from the antenna end. H1.1 carries CAN_L and H1.3 carries CAN_H. H2.29–32 provide the common stack reference. Keep the battery sense return `GND_BMS_RAW` separate. The two IHU transceivers share one tap on the stack. The full assembly has five CAN A transceivers on four boards.

| Assembly | First 120 Ω end | Intermediate boards | Second 120 Ω end |
|---|---|---|---|
| Radio → IHU → EPS | Radio JP1 closed through R5 | IHU JP1 open | Removable 120 Ω plug across H1.1 and H1.3 at the EPS end. Leave R13 unpopulated. |
| Radio → IHU → EPS → carrier | Radio JP1 closed through R5 | IHU JP1 open, EPS R13 unpopulated, plug removed | Populate R53 on the carrier only after physical continuity checks (D06). |

- **Radio end.** The [assembly BOM](../../hardware/comms/releases/review_20261004_1100/assembly/BOM.csv) includes R5. [JP1 was excluded from factory assembly](../../hardware/comms/releases/review_20261004_1100/evidence/assembly-exclusions.json). Confirm the fitted header, link and continuity through R5 (D09). With the radio isolated and unpowered, closing JP1 should give about 120 Ω across the pair. If the link is unavailable, keep it open and use a single external 120 Ω terminator at that end.
- **Carrier end.** Use the [D01 adapter or bridge](#d01-stack-configuration-and-interconnect). Record its length and verify continuity to R53 and U22 before moving the termination. Leave the passive termination present when the carrier is powered down. If the carrier is physically removed, restore the EPS plug with the extension removed.
- **Bench instrumentation.** Use a short, unterminated analyzer tap with stack GND. For an external cable use nominal 120 Ω twisted pair plus a reference conductor. If the cable extends the trunk, move the end termination to its far end. Count adapter termination in the two-end total. Avoid a star. Aim for at most 100 mm of added analyzer stub as a bench setup recommendation. Log actual lengths and confirm margin on the scope before setting a maximum. See [TI CAN termination](https://www.ti.com/lit/ds/symlink/tcan337g.pdf#page=27) and [stub guidance](https://www.ti.com/lit/an/slla270/slla270.pdf#page=9).

#### Nominal bit timing

**Classical CAN at 500 kbit/s**, standard 11-bit identifiers, 0–8 data bytes. Disable CAN FD and bit-rate switching. Target a single sample at **87.5%** for comparison on the bench. Each bit lasts 2 µs, so the target sample instant is 1.75 µs. The following settings are candidates for testing. Confirm the fitted clock and read back each controller.

| Node | Clock and timing | Verification needed |
|---|---|---|
| EPS and both IHU STM32G0B1 nodes | With a 16 MHz FDCAN kernel and divider 1, use nominal prescaler 2, segment 1 of 13 time quanta (TQ), segment 2 of 2 TQ and synchronization jump width (SJW) of 2 TQ. Including sync, 16 TQ × 125 ns = 2 µs. These are actual counts. | Confirm the [EPS clock and timing](../../hardware/eps/design/rev_b_pin_and_fit_study.md) against Y1. Check each IHU clock independently. The LC3103 predecessor test used HSI16. |
| Radio U1, MCP25625 | Y3 supplies 16 MHz. Current CNF1/2/3 = `00 F0 86` hex. Sync + propagation + phase 1 + phase 2 = 1 + 1 + 7 + 7 TQ, SJW 1. Triple sampling ends at 56.25%. | Compare with `40 AE 81` hex, 1 + 7 + 6 + 2 TQ, SJW 2, single sample at 87.5%. Both yield 500 kbit/s. Keep the current profile as the control. |
| Jetson carrier | Request the same nominal rate and sample point on native CAN. | Log the actual kernel clock, timing segments, SJW and interface state. The [Pi bench setup](../../firmware/payload/can_setup.py) targets an external MCP2515. |

**Timing margin.** The [radio initialization and receive checks](../../firmware/transceiver/main.c) and [RF service](../../firmware/transceiver/rf_service.h) depend on the current register values. Compare profiles with the same traffic and wiring before choosing a firmware change. Different sample points alone do not prove a communication failure. At 16 TQ with SJW 2 and phase 2 of 2 TQ, the [MCP25625 timing equations 3-6 and 3-7](https://www.microchip.com/content/dam/mchp/documents/OTH/ProductDocuments/DataSheets/MCP25625-CAN-Controller-Data-Sheet-20005282C.pdf#page=22) give a symmetric oscillator tolerance of about ±0.49% per node for the candidate. The [STM32G0B1 HSI16 specification, table 44](https://www.st.com/resource/en/datasheet/stm32g0b1ke.pdf#page=86) allows ±1% temperature drift over 0–85 °C. Check clock error, transceiver and branch delays, and propagation across the intended operating range. Revisit clock calibration, clock source or segment settings if margin is insufficient.

#### Evidence to close D03

1. With all sources disconnected, check polarity and common return. Measure each end separately and the complete bus across H1.1/3. Expect approximately 60 Ω with both ends present. About 120 Ω suggests a missing end and 40 Ω suggests a third terminator. Record the actual fitted parts and adapter setting.
2. Capture both lines relative to local GND and their difference at both ends. Confirm dominant CAN_H above CAN_L, bit period, settling before sampling, ringing and common-mode margin. Record the harness, stub lengths, clock readbacks and firmware revisions.
3. Use an active peer for acknowledgement. Exercise bidirectional traffic and arbitration between the primary and a responding peer while the second IHU monitors passively. Compare both radio profiles with RF inhibited. Record frame counts, transmit and receive error counters and error frames. Check for unexpected errors or bus-off during normal operation.
4. Repeat with the carrier off, starting and running. Exercise EPS branch disable and re-enable, peer reset and controlled bus-off recovery. Confirm no backfeed or stuck dominant state and that healthy peers continue communicating. Archive captures and results for each stage in the workbook’s **CAN A** sheet.

### D04 dual-IHU command authority

**18 December 2026 · Provisional bench policy accepted.** In the normal dual-node setup, node A is the sole IHU that may issue stack commands. Node B is a powered, listen-only monitor on CAN A. **No automatic takeover.** CAN B stays inactive. These are requirements for the engineering build. Firmware implementation and bench acceptance remain open.

**Command authority throughout this ICD.** The primary is the single provisioned IHU, normally A. A and B identify physical nodes. After the isolated manual transfer below, B alone performs the primary’s duties, including STOP, EPS requests, radio session setup and polling. A stays isolated. The listen-only rule applies to a node provisioned as monitor. Keep each operation inhibited until its checks have passed for the replacement configuration.

| Configuration | JP3 · A (U6) | JP4 · B (U2) | CAN A behavior |
|---|---|---|---|
| First stack bring-up | Fitted | Open | A alone may command after startup checks. Use another active endpoint for CAN acknowledgement. |
| Dual-node bench | Fitted | Fitted | A commands through U7. B observes through U3. Qualify B’s silent startup separately before connecting it to the live stack. |
| Manual replacement on the bench | Open, A isolated | Fitted | Only explicitly reprovisioned B may command, after the checks below. Removing A alone gives B no authority. |

**Assembly.** [JP3 and JP4](https://github.com/ngrabbs/ember/blob/e05656f317642483a16f9b01b68eccd311dfa0d8/hardware/ihu/kicad/README.md) are soldered feed links. Change them with power removed. The local 3.3 V rails are separate, but both nodes depend on the same 5 V feed and CAN A pair. The [D02 allocation](#d02-regulated-rail-allocations) stays 100 mA combined. Keep IHU JP1 open under D03. On this board JP1 selects CAN A termination. The [v0.1 watchdog description](../architecture/inhibit_and_deployment.md) applies to older hardware.

#### Boot and loss of authority

1. **Start silent.** At power-up, watchdog reset or brownout, hold TX recessive and clear pending transmissions, commands and peer sessions. Match the full [96-bit STM32 UID](https://www.st.com/resource/en/datasheet/stm32g0b1ke.pdf#page=1) to the recorded assembly, physical node and authorized role before enabling transmission. Reject duplicate primary assignments during provisioning. A missing, invalid or mismatched assignment leaves that node silent. Log UID, role, firmware revision, reset cause and boot ID locally. A CAN identifier alone cannot establish which processor sent a frame.
2. **Primary.** Enter SAFE after identity and local checks. Confirm clock and D03 timing before enabling normal CAN A operation. Allow discovery and fresh status exchanges first. Confirm the relevant peer’s current state and permissions before issuing operational commands. Reconcile interrupted actions with the endpoint. Never replay a pending power or RF command after reset. EPS retains local protection and the radio retains its own RF controls.
3. **Monitor (B in the normal configuration).** Configure B’s FDCAN1 in [bus monitoring mode](https://www.st.com/content/ccc/resource/technical/document/reference_manual/group0/2f/21/cb/33/78/80/42/64/DM00371828/files/DM00371828.pdf/jcr%3Acontent/translations/en.DM00371828.pdf#page=1193) (`CCCR.MON = 1`) before starting it. B may receive and log locally. It sends no frames, ACKs or dominant error flags. Block discovery, scheduled traffic, command replies, beacon requests and console changes to normal CAN mode. If expected traffic disappears, record the last observation and mark state stale. Loss of traffic, a reset, a bus fault or a timeout never grants authority. See [D12](#schedule-and-deadlines) for polling and response targets. B’s loss alarm threshold remains open.
4. **Manual transfer only.** Power down, open JP3 and disconnect alternate feeds including the debugger. Confirm A’s local rail is off, its bus interface is passive and no backfeed is present. If A still holds the bus dominant, stop. Retire A’s primary configuration and explicitly authorize B’s UID as the only primary. Invalidate the previous sessions, queued work, permissions, requests, shutdown replies, running delays and pending cuts at every affected endpoint. Repeat silent startup, UID, SAFE and timing checks. Establish fresh CAN A sessions, reconcile actual state and repeat the relevant qualification checks before issuing new commands. Keep A isolated until a powered-down reconfiguration restores exactly one authorized primary. No automatic return to A.

#### Hardware and firmware limits

The [shared IHU drawing](https://github.com/ngrabbs/ember/blob/e05656f317642483a16f9b01b68eccd311dfa0d8/hardware/ihu/kicad/node.kicad_sch) and PCB now identify U7/U8 and U3/U4 as TCAN337GDR. On the [TCAN337G](https://www.ti.com/lit/ds/symlink/tcan337g.pdf#page=4), pin 5 is the unused open-drain FAULT output and pin 8 is S (high selects silent mode). R49/R50 and R46/R47 are unpopulated pull-down options. S has an internal pull-down and no MCU control. Monitor silence depends on correct controller configuration. Neither processor can independently disconnect a faulty peer.

The [bench CAN worker](../../firmware/ihu/runtime.c) requests normal mode at startup. The [application](../../firmware/ihu/app.c) can issue background discovery and accept a console request for normal mode. The [UHF startup profile](../../firmware/ihu/README.md) requests a beacon even with `RX_ONLY`. A monitor needs a role check before controller startup and at every transmit and mode-change entry point. SAFE or RF receive-only settings alone cannot enforce CAN silence.

**CAN B stays inactive.** H1.2 low and H1.4 high reach IHU U8/U4 and radio U4 only. EPS and the routed carrier have no taps. Leave both JP2 links open (IHU R44, radio R6), keep both IHU FDCAN2 controllers inactive with TX recessive and hold radio `CAN_B_STBY` high. No traffic, fallback route or CAN B test campaign is planned. The [radio boot code](../../firmware/transceiver/main.c) still checks both MCP25625 devices over SPI before opening CAN A. A missing or unresponsive second controller can therefore prevent radio startup on CAN A even with its transceiver in [standby](https://www.microchip.com/content/dam/mchp/documents/OTH/ProductDocuments/DataSheets/MCP25625-CAN-Controller-Data-Sheet-20005282C.pdf#page=7).

**Evidence to close D04.** Record the UID pair, firmware builds, strap states and current on the **IHU roles** worksheet. Use the CAN A TXD breakouts (A J8.7, B J4.7) and a bus trace to distinguish senders. Demonstrate a silent monitor during cold start, reset, loss of A and attempted console transmission. Check rejection of invalid roles. After manual transfer, verify that A remains isolated without backfeed and that peers reject A’s old requests. Show that a delayed reply cannot trigger a pending cut. Capture B negotiating fresh sessions and acting as sole primary for qualified operations. Probe supply direction and cable approval remain open under SVC-02.

### Startup and shutdown responsibilities

1. **Local start.** The EPS essential converters start independently of an IHU command. Keep the payload switch off. Both IHU nodes start silent when powered. Apply the [D04 role checks](#d04-dual-ihu-command-authority) before enabling CAN transmission. Verify radio TX remains inhibited during rail ramps and reset.
2. **Bring up CAN A.** High or floating EPS STB leaves the branch off. EPS firmware must enable it locally with TX recessive and STB low. The 20 ms wait on the branch drawing is provisional. Check `3V3_CANA` and TP9 before relying on communication. A disabled transceiver cannot receive the command to power itself.
3. **Admit the load.** Complete read-only bring-up and the [D08 supervised checks](#payload-on-conditions). Only the authorized IHU may request ON. EPS rechecks local conditions before asserting PB15. Observe TP11 and the load input. Only after the carrier boots can its Jetson answer CAN. Keep switch command, observed rail, CAN response and camera readiness separate.
4. **Normal stop.** Apply the [D07 shutdown rule](#d07-payload-shutdown-and-recovery). Wait for the final data-saved reply and the qualified delay. Keep automatic timed cuts disabled until qualification.
5. **Fault or reset.** Keep protection and fault clearance local to EPS. On loss of the primary, the monitor remains silent. Use operator-only fallback on the bench and require explicit recovery under D07. Return the radio to [D09 muted startup](#d09-radio-implementation-and-rf-startup) after reset. The existing [UHF bench profile](../../firmware/ihu/README.md) sends a beacon before `RX_ONLY` and does not meet D09.

### D06 payload carrier qualification

**20 December 2026 · Fit 6 proposed. Ordering and fabrication on hold.** The [ground prototype](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/review/ground-prototype/README.md) is the BQ-06 candidate. The [historical verification record](#verification-record) covers PR #114 at `ce25a5a`. Repeat the affected checks before accepting the new revision. Record the exact release commit, assembly options and test results on **Carrier gates** in the [workbook](EMBER-Electrical-ICD-v0.2.xlsx). Keep D06 open through bench review.

#### Before fabrication

1. **Review the 5 V supply.** PR #114 restored C54 at `636eda4`. The nine 47 µF parts are present in the schematic and PCB. Check the release BOM and fitted parts. The [updated supply review](https://github.com/ngrabbs/ember/blob/ce25a5aa72e3212c89fae6219932fde308b46fa6/hardware/payload_compute/FiveVolt.md) estimated 86.9 mV for the former assumptions. The [ground-only R40 selection](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/review/ground-prototype/README.md#assembly-review) leaves about 81 mV for further drop to J3 under the revised assumptions. Verify 4.75–5.25 V at J3 with dummy loads first. Start at 7.2 V and check 8.4 V under approved conditions. A 6 V cold start remains unproven. Check startup, stability and droop under the 2.128 A design step and a separate 2.64 A stress case near the minimum supported input. Measure actual slew and duration before accepting the 7 W build.
2. **Check installed fit.** The [assembly review](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/Models.md) covers the fitted PCB components. Check the EPS bridge at both ends, retention, H1/H2 clearance to mounting hardware, J3 insertion with the module and cooler, J2 finished holes and plug access, and the three ribbon paths. Document actual mating parts and tolerances under D01. Confirm the six-layer stackup and 95 Ω CSI and 85 Ω PCIe targets with the fabricator.
3. **Repeat checks on the release files.** Compare H1/H2 and socket pins against this map. Require zero opens, active ERC/DRC errors and parity differences on the saved and refilled design. Review warnings, exclusions, rendered drawings, copper returns and assembly files. Regenerate fabrication, BOM and placement outputs from that same revision.

#### Bench sequence after release for prototype fabrication

| Stage | Required evidence before proceeding |
|---|---|
| 1 · Power off | Check polarity, shorts and isolation. Verify H2.45 and H2.46 separately to U8.3 and U18.8/12, all four returns and the isolated bridge. Check H1.1 → U22.6 and H1.3 → U22.7. On the logic side verify J3.145 → U22.1 and U22.4 → J3.143. |
| 2 · No module | Use a current-limited source, dummy loads and simulated module controls. Scope input, U8 `3V3_AON`, U18 `5V0_MODULE` at J3.251–260, power-good and U17/U1 enable. Check cold start, minimum input, load steps, overshoot, ripple and inrush. Before fitting the module, confirm regulated socket voltage stays within 4.75–5.25 V under load, reset gates U19/U20 and no I/O backfeeds an unpowered module. |
| 3 · Cooled module | Provision microSD and boot firmware externally. USB and FORCE_RECOVERY are NC. Confirm the exact module, native CAN pinmux, image, console and [7 W mode](https://docs.nvidia.com/jetson/archives/r36.4.4/DeveloperGuide/SD/PlatformPowerAndPerformance/JetsonOrinNanoSeriesJetsonOrinNxSeriesAndJetsonAgxOrinSeries.html) with Wi-Fi absent. [P3767-0005](https://docs.nvidia.com/jetson/archives/r36.4.4/DeveloperGuide/IN/QuickStart.html) is the D11 development module. Check [5 V module input](../../hardware/payload_compute/design/Jetson_Orin_Nano_Series_DS-11105-001_v11.pdf#page=34) at the socket over the running load range (4.75–5.25 V). The 7 W setting excludes carrier loads and does not cap boot peaks. |
| 4 · CAN A and stop | After continuity passes, remove the EPS plug and fit R53 at the carrier end. Confirm about 60 Ω unpowered across the trunk. Check communication at 500 kbit/s with the D04 primary commanding and any monitor silent. Verify behavior with the carrier off, booting and running. Capture the shutdown sequence below before adding cameras. |
| 5 · Cameras and stack | Power down between cable changes. Test J4, J5 and J6 separately, then together. Record cable orientation, mux selection, I²C response, frames, drops, temperatures and resets. Repeat boot, capture and shutdown through EPS. Log TP11 and carrier voltage, contact sharing, peak current and duration per D05. Verify the D02 rails stay within limits under concurrent load. |

**Sequence checks.** Verify stable module input before `POWER_EN` (J3.237) rises and release of `SYS_RESET*` (J3.239) before carrier I/O turns on. Confirm that asserting `SHUTDOWN_REQ*` (J3.233) clears U17 and drops enable while the EPS feed is still present. From reset assertion verify the module-facing 3.3 V and 1.8 V rails turn off within **1.5 ms** and **4 ms** respectively. Document the off thresholds and verify full discharge before restart per [NVIDIA DG-10931 §6.1](../../hardware/payload_compute/design/Jetson_Orin_Design_Guide_DG-10931-001_v1.5.pdf#page=27). U22 loses power with `3V3_CARRIER`. CAN silence cannot prove halt. Use [D07](#d07-payload-shutdown-and-recovery) for cutoff and restart. Use the [D11 ground assembly](#d11-payload-assembly-and-operating-power). Keep the flight assembly and higher-power options open. Close D06 only for the tested configuration after the payload and EPS reviewers accept the traces and resolve failures.

### D07 payload shutdown and recovery

**18 December 2026 · Attended 7 W ground tests.** Use a qualified delay after the final application reply. Record every such cut as **shutdown unconfirmed**. Automatic timed cuts stay disabled until the interval is measured, reviewed and implemented. A timeout or lost link requires an operator. Electrical protection always takes priority.

The [carrier latch](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/kicad/p22_reset_run_core.kicad_sch) acts locally. J3.233, J3.237 and J3.239 have no stack return signal. U22 loses power during shutdown. The [EPS switch](../../hardware/eps/kicad/payload_power_simple.kicad_sch) has no output or fault readback. Neither CAN silence nor a PB15 command proves a clean halt or a discharged feed.

#### Planned stop after timing qualification

```mermaid
sequenceDiagram
    participant P as D04 primary
    participant J as Jetson
    participant E as EPS
    P->>J: Stop request with current session and request ID
    J-->>P: Accepted
    J->>J: Stop capture, finish writes and check storage
    J-->>P: Data saved, powering off
    Note over P: Start delay on first valid receipt
    J->>J: Request Linux poweroff
    Note over J,E: EPS stays on. No halt signal returns to the primary.
    P->>P: Wait the qualified delay and recheck authority and EPS session
    P->>E: Request feed off once
    E->>E: Drive PB15 low
    E-->>P: Report command state
    Note over P,E: Shutdown unconfirmed. Measure actual decay separately.
```

- **Jetson.** Reject new work, drain or safely cancel captures, finalize results and metadata, and check [file and directory synchronization](https://man7.org/linux/man-pages/man2/fsync.2.html). On failure report an error and withhold the final reply. Send that reply while CAN is available, then promptly request [orderly Linux poweroff](https://www.freedesktop.org/software/systemd/man/latest/systemd-poweroff.service.html). Only application data is covered by this reply. Linux can still stall afterward.
- **D04 primary.** Match the current authority, boot sessions and outstanding request. Only the first valid final reply starts the monotonic timer. Ignore duplicates and stale replies. A CAN frame ACK, command acceptance or heartbeat cannot start it. Expected loss of Jetson traffic after that reply is distinct from losing the bus or EPS. Before requesting OFF, verify authority, a live EPS session and no contradictory status, reboot or fault. A role change cancels the timer and pending OFF. A replacement must start a new STOP exchange. Keep any monitor passive and CAN B inactive.
- **EPS.** Validate the fresh OFF command and report commanded state separately from measured state. If the reply from EPS is lost, record the outcome as unknown and reconcile it before any further operation. Never replay a pending command after reset.

#### Qualifying the delay

Use the [D06 assembly](#d06-payload-carrier-qualification) with automatic cutoff inhibited. Align IHU receive timestamps, CAN frames, Linux console and scope captures. Hold the EPS feed up throughout this measurement.

1. Start at receipt of the complete final reply by the primary. Observe `SHUTDOWN_REQ*` falling, `POWER_EN` falling, reset assertion and loss of both switched I/O rails. Use the last verified shutdown event, including module power-down evidence and both rails below documented off thresholds. Capture current and console history to distinguish an orderly stop from a reset or fault.
2. Check 3.3 V and 1.8 V discharge from reset assertion against [NVIDIA figure 6-5](../../hardware/payload_compute/design/Jetson_Orin_Design_Guide_DG-10931-001_v1.5.pdf#page=30). Require 3.3 V off in less than 1.5 ms and 1.8 V off in less than 4 ms. If a rail is already off at reset, record zero and preserve its earlier edge in the trace. These limits cover I/O discharge only. `5V0_MODULE` and `3V3_AON` can remain live until EPS removes the feed.
3. Repeat at idle, during capture and heavy storage writes, with all cameras, across the supported supply and temperature range. Check stored results and filesystem health on the next boot. Investigate failures before accepting any interval. Set the candidate delay to the **longest verified reply-to-shutdown interval plus a documented positive margin** for timing error, workload variation and timer resolution. Round the implemented interval up to a whole timer tick. Record the basis and traces in **Shutdown timing**. Review again after hardware, image, storage or workload changes.
4. Validate the resulting cut separately. Capture PB15, TP11, carrier input, 5 V, AON and current through discharge. Verify no early cut, backfeed or unintended restart. Keep the delay, reply timeout, off thresholds and minimum off-time open pending measurements.

#### Exceptions and restart

| Event | Required behavior |
|---|---|
| No valid final reply, timeout, lost primary, broken link or invalidated session | Cancel the normal cut, flag the unresolved state and alert the bench operator. No automatic fallback deadline or takeover. If the feed remains on, maintain supervision. A late reply cannot rearm a cancelled cut. Any operator-forced removal is potentially unclean. |
| Trip, source inhibit, unsafe supply or EPS reset | Allow immediate local protection. Hold PB15 low through EPS reset. Record the interruption and last known state. Test sudden power loss separately against [NVIDIA figure 6-6](../../hardware/payload_compute/design/Jetson_Orin_Design_Guide_DG-10931-001_v1.5.pdf#page=30). |
| Restart | Verify TP11 and local discharge, minimum off-time and safe supply conditions. After a forced cut, trip or reset require operator review and explicit fault clearance at EPS. Keep PB15 low during and after clearance. Only a fresh authorized IHU ON request may reapply power. No automatic retries. |

**Recovery limitation.** U15 has MODE open. [TI table 8-1](https://www.ti.com/lit/ds/symlink/tps2663.pdf#page=28) allows its latch to reset on a shutdown-input cycle, undervoltage recovery or source cycling. A sag with PB15 still high can therefore defeat a software-only restart rule. Test that case under supervision. Demonstrate restart inhibition or revise the hardware before relying on unattended operation.

**Engineering A bench implementation.** The [Jetson responder and IHU procedure](../../firmware/payload/engineering_a.md) implement the two-stage [D12 STOP service](#d12-can-traffic-and-communications-capacity) with simulated poweroff by default. The legacy [Pi responder](../../firmware/payload/payload.py) remains diagnostic only for this exchange. [EPS health](../../firmware/ihu/engineering_a/eps_health.md) is read-only. The [D08 simulation](../../firmware/ihu/engineering_a/eps_power.md) exercises an explicit OFF after a synthetic post-A6 delay. Physical switching and automatic cutoff remain inhibited. Qualify the final deadline and delay separately. Verify delayed, duplicate and missing replies, write failures, a post-reply hang, bus loss, resets, trips and fault clearance.

### D08 EPS health and commands

**18 December 2026 · D08 interface decisions complete for the attended bench.** EPS reads the charger and isolated battery monitor locally. Report controller, charger and pack health separately over CAN A. Include the three fault or alert inputs, reset and CAN status and the commanded payload state. Mark unavailable measurements explicitly. EPS is node 1. Use `0x6A0` for IHU requests and `0x6A1` for EPS replies. Start read-only. Only the authorized IHU may subsequently request guarded payload ON or OFF. Fault clearance stays local to EPS. The [freshness limits](#freshness-and-degraded-operation) are provisional. Apply the [supervised ON conditions](#payload-on-conditions). Native EPS implementation, numerical electrical limits and bench verification remain open.

#### What Rev B can report

The [EPS STM32](../../hardware/eps/kicad/controller.kicad_sch) owns two local buses. Only CAN A crosses the stack. The [Feather reader](../../firmware/ihu/eps_readout.h) accesses a charger directly and cannot reach these buses. Keep the D02 rail limits and 350 mA EPS reserve as bench checks, including CAN and isolated monitor power.

| Source | Health fields and units | Limits on interpretation |
|---|---|---|
| U1 controller | Boot ID, uptime (ms), reset cause, CAN state, TX/RX error counts, bus-off count and last command result. Report PB15 ON/OFF and PD3 released/held low as command states. | PB15 drives **one** feed on H2.45/46. PD3 controls the monitor interface supply. Neither indicates measured voltage. |
| U1 digital inputs | PC15 `SRC_FAULT` from U5, PA8 `EPS_CHG_ALERT_N` from U6 and PD0 `EPS_BMS_PRI_FAULT_N` from U9. Preserve pin levels and mark low as asserted. | Distinguish a source fault, a charger alert and an isolated supply fault. An alert alone gives no cause. A high input cannot qualify the source. |
| [U6 LTC4162](../../hardware/eps/kicad/charger.kicad_sch) on PB6/PB7, 7-bit `0x68` | VIN, VOUT, VBAT (mV), signed IIN and IBAT (mA), die temperature (°C), raw NTC, charger state, status, alerts, chemistry/cell configuration and ADC validity. | VIN is `VIN_CHG`, VOUT is `SYS_PWR_PERMITTED` upstream of the converters, VBAT is `BATT_PERMITTED`. IIN is positive into the system and IBAT positive toward the battery through R40. The switched load branches off on the battery side of R40. |
| [U7 BQ40Z50-R2](../../hardware/eps/kicad/bms_protection.kicad_sch) through U8 on PA9/PA10 | Pack and two series-group voltages (mV), signed net pack current (mA, positive charging), TS1/TS2 (°C), battery, safety, permanent fault and operation status words. | Qualify the 2S configuration, R44 calibration, tap order, both sensors and [status decoding](https://www.ti.com/lit/ug/sluubk0b/sluubk0b.pdf#page=134) under D10. Withhold state of charge (%) until the gauge is validated. Loss of this link does not establish loss of pack protection. |
| Unavailable on this revision | U15 power-good, trip, payload voltage or current, individual contact currents, 5 V and 3.3 V rail feedback, RBF position, individual panel output and a payload halt signal. | U15 PGOOD, FLT and IMON are unwired. J7–J10 share `SOLAR_COMBINED`. U13 fault ends at TP9 without a controller input. Use external instruments for TP9, TP11 and rail checks. Report missing measurements as unavailable, never zero or inferred good. |

**Current conversion.** Preserve the [U6 register definitions](../../firmware/shared/ltc4162_registers.h) and validate packet error checking, 2S configuration and ADC status before converting. R37 and R40 are **33 mΩ each**. Using the [LTC4162 scale](https://www.analog.com/media/en/technical-documentation/data-sheets/LTC4162-L.pdf#page=45), each signed count is 1.466 µV / 0.033 Ω ≈ 44.42 µA. Test ±1000 counts against ±44.42 mA before rounding. The [legacy converter](../../firmware/ihu/power_packet.h) assumes 10 mΩ and would overstate both currents by **3.3×**. Give Rev B a distinct version and source in the [ground dictionary](../../ground/ember/dictionary.json). Keep R44 (2 mΩ) and U7 net pack current separate from both charger readings.

#### Freshness and degraded operation

**Provisional limits adopted for the attended bench.** Use independent monotonic timers. A reading is stale **at or above** its limit. Missing, unqualified, invalid or failed required data blocks a new ON immediately, even before the timer expires. Start with no valid history after a reset.

| What ages | Refresh rule | Stale at |
|---|---|---|
| EPS health at the primary IHU | Poll at **1 Hz**. Time from receipt of the last complete, valid health reply matching the outstanding request and current sessions. Discovery, HELLO, partial packets and duplicates do not count. Give qualified control requests the next free slot. | **3 s** |
| U7 pack data | EPS reads locally at **1 Hz**. Age the oldest required measurement or status independently of CAN traffic. Verify the gauge is awake. Its [normal status update interval is 1 s](https://www.ti.com/lit/ug/sluubk0b/sluubk0b.pdf#page=46) and sleep changes the measurement schedule. | **3 s** |
| U6 charger measurements | Use the age of the last valid conversion, allowing for the [roughly 5 s slow mode](https://www.analog.com/media/en/technical-documentation/data-sheets/LTC4162-L.pdf#page=21). The battery-only exception below applies solely to a confirmed inactive ADC. | **6.5 s** |

Include quality (valid, unqualified, unavailable, stale or read error), sequence and age in ms for each source. Account for transport delay and elapsed time at the IHU. Keep read time separate from measurement time. A register reread, a new CAN reply or the [ADC valid bit](https://www.analog.com/media/en/technical-documentation/data-sheets/LTC4162-L.pdf#page=47) cannot establish a new conversion. Where sample time is unavailable, use a verified upper bound for the active mode or flag the value unqualified. Retain last-good values only with their original age and degraded quality.

Keep reporting healthy sources when another fails. If the payload is already running, flag stale data for the operator. **Staleness alone never triggers OFF.** Preserve D07’s live-session checks, operator-only fallback and immediate electrical protection. Recovery of telemetry never starts the payload.

#### Payload ON conditions

**All applicable checks must pass for each new ON.** The authorized IHU checks the latest health and bench release before sending the request. EPS rechecks the session, local inputs and required measurements immediately before asserting PB15. Reject a failed check, report the reason and leave the feed command unchanged. Never queue an inhibited request for later execution.

| Who checks | Required evidence |
|---|---|
| Authorized IHU and EPS | Read-only bring-up complete, current D04 primary, live EPS session, fresh health and a new matching request. Resolve any uncertain prior switch result. No unresolved fault, inhibit or pending clearance. |
| EPS, all power modes | Check PC15 source fault, PA8 charger alert and PD0 monitor supply fault. Resolve any assertion before ON. Require a commissioned, awake U7 with discharge permitted and no blocking battery, safety, permanent fault or operation status. Verify fresh pack voltage, **both** series-group voltages, signed pack current and **both** TS1/TS2 temperatures against approved limits. State of charge and charger IBAT cannot replace these checks. |
| EPS, external input present | Require valid U6 status and fresh, in-limit charger measurements. Reject a stopped ADC, read error, unexplained missing data or uncertain source mode. External input never waives the pack checks. |
| EPS, confirmed battery only | Allow an inactive U6 ADC only when the bench source configuration and current charger status and settings confirm battery-only operation with conversion off. Mark those measurements unavailable. Keep all other checks, including U6 communication and alerts. A missing reply, a stale active ADC or an unknown mode cannot invoke this exception. |
| Bench operator before the request | Confirm both RBF switches in the run position, the approved source and D02 regulated rails within limits, and the correct D06 configuration. Measure TP11 and carrier discharge, rule out backfeed and observe the minimum off-time. After a forced cut, trip or reset verify operator review and explicit local EPS clearance. Record the checks for this attempt. Rev B cannot sense these external conditions through PB15. |

**Hold live payload ON until the applicable electrical limits are approved.** Begin with a current-limited 2S simulator and dummy load, with the module removed. Use D05–D06 to qualify source and carrier voltage under sag, inrush, current, duration and the switched path. Use D07 to set discharge thresholds and minimum off-time. D10 owns pack, sensor, protection and source limits. The [commissioning manifest](../../hardware/eps/design/rev_b_bms_commissioning_manifest.json) still leaves key limits unset. Do not substitute defaults. Once released, start with the cooled 7 W build without Wi-Fi. D07 timed cuts remain separately inhibited until shutdown qualification.

**Startup margin.** With nominal R84/R85, the [U15 rising UVLO range](https://www.ti.com/lit/ds/symlink/tps2663.pdf#page=6) gives 1.176–1.224 V × (1 + 41.2/10) ≈ **6.02–6.27 V** at `BATT_PERMITTED`, before divider tolerances, leakage and source sag. Neither the 6.0 V D05 load case nor 6.27 V sets an approved ON threshold. Check cold start and loaded operation separately.

#### CAN A requests and replies

Use the [D03 bus](#d03-can-a-topology-and-timing) at 500 kbit/s with standard 11-bit identifiers and 0–8 bytes per frame. Only the [D04 primary](#d04-dual-ihu-command-authority) initiates requests. Any configured monitor listens silently. CAN B stays inactive.

| Exchange | IHU → EPS | EPS → IHU | Meaning |
|---|---|---|---|
| [Discovery](../../firmware/comms_transport/device_registry.h) | `0x700` | `0x701` | One 8-byte frame each way. Version 1, node 1, nonzero 16-bit nonce, nonzero 32-bit sender boot ID, big-endian. Echo the nonce and replace the IHU boot ID with the EPS boot ID. Discovery grants no control. |
| EPS service · node 1 | `0x6A0` | `0x6A1` | Begin with HELLO, firmware identification and health. After read-only checks, allow only guarded payload ON and OFF from the authorized primary. No CAN fault-clear command. |

The Engineering A [registry](../../firmware/comms_transport/device_registry.h) assigns node 1 and this service pair to `EPS_REV_B`. Other builds retain the future `EPS_NEXT` placeholder. The assigned pair has higher arbitration priority than the existing 0x7xx bench traffic. Preserve the [ping](../../firmware/comms_transport/uplink_ping.h) and [radio startup](../../firmware/comms_transport/uhf_startup_link.h) allocations. Validate priorities, worst-case latency and load under D12.

**D12 transport.** Allow one outstanding EPS transaction. Use the [v1 service packets](#service-packets) for HELLO, firmware info, health and guarded switch requests. The 4-byte query and 96-byte health allocation require 7 + 30 frames at 1 Hz. Verify the layout, validity flags, age encoding and status transitions against firmware and the ground dictionary.

#### Command rules

1. **Start read-only.** Discover EPS, exchange HELLO and firmware identity, then read health. During bring-up, reject both ON and OFF without changing PB15. Enable payload commands only after the read-only checks pass and EPS can verify the current D04 primary and session. Only that primary may request a switch. No arbitrary register access, charger or gauge writes, essential rail switching, CAN supply control or remote reset.
2. **Check authority and freshness.** Bind a command to the authorized primary boot, current EPS boot and a new nonzero request number. Invalidate old state on either reset or a D04 transfer. Reject the former primary’s requests and repeat read-only bring-up with the replacement before allowing new commands. IDs and CRC detect mix-ups and corruption. They do not authenticate a sender. Define and test the authority check before enabling writes.

   **D12 session fields.** In a direct request the sender and origin identify the primary boot. Include the expected EPS boot in the body. Use nonzero 32-bit IDs, advance the request number per transaction and renew the session before reuse. EPS replies as itself and echoes origin and request.

3. **Set the feed explicitly.** Permit only ON or OFF for both D05 contacts together. Reject malformed, out-of-session, stale, out-of-order, unauthorized or inhibited requests without changing PB15. For an exact duplicate in session, return the saved result without switching again. Keep the original result distinct from the current command state. Reject reuse with different contents. Report request result, reason and commanded state separately from actual power. On a lost reply mark the outcome unknown, re-establish the session and read state before another command. Never retry a switch automatically.
4. **Enforce [D07](#d07-payload-shutdown-and-recovery).** Apply all [ON conditions](#payload-on-conditions) before starting or restarting. The authorized primary may request a normal OFF only after the matching data-saved reply and qualified delay. Automatic cuts remain disabled pending qualification. Record a timed cut as **shutdown unconfirmed**. A missing reply or broken session requires the operator. Immediate protection still applies. Hold PB15 low through EPS reset.
5. **Clear faults locally at EPS.** After a trip, forced cut or reset, require operator review and explicit clearance at EPS. Reject remote clearance, including from the authorized IHU. Neither ON nor OFF clears a fault. Clearance leaves PB15 low. Restart requires a separate, fresh authorized ON after the D07 discharge checks.

#### Offline switch exercise

The [Engineering A host simulation](../../firmware/ihu/engineering_a/eps_power.md) uses the [D12 service](#service-packets) and [EPS_REV_B_SWITCH](../../ground/ember/dictionary.json) layout `0x81` for A2/A3. Reserve this layout for simulation. A2 sets one target for H2.45/46 and includes the expected EPS boot and last observed controller sequence. A3 returns the result, reason, commanded state at decision, target and sequence. Each direction uses eight frames. Subsequent A1 health reports remain separate from that historical result.

The test supervisor supplies operator checks, source mode, fixture limits and simulated A6 evidence out of band. This does not establish live authority or qualify a cut delay. The STM32 allowlist and original EPS bench responder remain read-only. Verify the [offline procedure and recovery cases](../../firmware/ihu/engineering_a/eps_power.md#failure-and-recovery) before the separate hardware checks below.

#### Evidence to close D08

- **Cold boot.** Capture PB15 low, recessive TX, PB9 low, `3V3_CANA`, TP9 and first valid discovery. Verify the provisional 20 ms startup wait without any IHU enable. Check [STM32 alternate functions](https://www.st.com/resource/en/datasheet/stm32g0b1ke.pdf#page=56) together on the board. Use I²C1 on PB6/PB7, I²C2 on PA9/PA10 and FDCAN1 on PA11/PA12. Check UCPD dead-battery configuration before GPIO use.
- **Sensor independence.** On the [isolated branch](../../hardware/eps/kicad/bms_isolated_power.kicad_sch), verify both U8 rails above 3 V for 1 ms before 100 kbit/s polling. Test PD3 and PD0, a missing gauge, charger ADC off, checksum errors and stuck buses. Preserve controller reporting and bound each local transaction. Check sign and scaling against independent instruments without bypassing R44.
- **Freshness and admission.** With valid inputs and a controlled clock, test each age independently at 2,999/3,000 ms for EPS and pack and 6,499/6,500 ms for charger conversions. Inject read errors before expiry, freeze a sample while CAN replies continue, change source mode and introduce a fault between poll and ON. Demonstrate rejection with no delayed start. Verify the battery-only exception separately. With a dummy load on, stale data alone must leave the command unchanged.
- **Command tests.** With the live carrier disconnected, verify that ON and OFF during read-only bring-up, unauthorized requests and remote fault-clear attempts leave PB15 and fault latches unchanged. Verify that local clearance alone cannot restart the load. Capture CAN, PB15 and TP11 during startup, rejection, duplicate requests, dropped fragments, lost replies, bus-off and either controller resetting. Verify recovery and D07 on the staged 7 W build before release. Record firmware versions, threshold rationale and traces in **EPS commands**.

### D09 radio implementation and RF startup

**18 December 2026 · Y24 and receive-only startup adopted for ground integration.** Fit the [purchased Y24 transceiver](../../hardware/comms/releases/Y24-order-record.md) with the original Raspberry Pi Pico (RP2040). Begin every boot and reset with RF muted. Allow reception only after local checks and a fresh session with the authorized IHU. **No transmission is authorized by this baseline.** TX permissions and timing remain open.

#### Hardware to verify

- **RF path.** Use the [single-port UHF design](../../hardware/comms/design/overview.md) with U11 (PE4259) at J9, U8 (ADL5602) for TX and U9 (PSA4-5043+) for RX. The nominal 435 MHz receive LO and 437 MHz transmit carrier are [design frequencies](../comms/frequency_plan.md). Record the actual [bench profile](../comms/radio_config.md) and peer frequency separately. The 434.994550 MHz bench uplink is offset from the receive LO.
- **Assembly.** Check Pico orientation and continuity at J6/J7, including GP10 at J6.14, GP11 at J6.15, GP16 at J7.20, GP20/21 at J7.15/14 and GP27 at J7.9. The [factory exclusions](../../hardware/comms/releases/review_20261004_1100/evidence/assembly-exclusions.json) include the headers, both jumpers and test points. Check the fitted J9 launch and solder joints. Verify U12 against the [ordered BOM](../../hardware/comms/releases/review_20261004_1100/assembly/BOM.csv) and [switch drawing](../../hardware/comms/kicad/RF_Switch.kicad_sch), which specify TLV73330PDBVR. The [integration note](../../hardware/comms/design/single_antenna_integration.md) lists TLV75530PDBVR.
- **CAN.** Keep radio node 2 on [D03 CAN A](#d03-can-a-topology-and-timing). Verify JP1 closed through R5 (120 Ω), about 60 Ω across the complete unpowered trunk and the D03 timing comparison. Leave JP2 open on the R6 branch. Hold GP3 high for CAN B standby and keep CAN B inactive under D04. Both MCP25625s must respond to the existing local startup checks. A local chip check requires no CAN B bus traffic.
- **Power.** Use the D02 allocations of 400 mA at 5 V and 150 mA at 3.3 V. Check both ramp orders, the U15-delayed local 5 V, the switch’s 3.0 V rail and Pico power via D14, including USB-only and backfeed cases. U8 and U9 remain biased when drive is muted. Neither a D08 payload OFF nor a healthy EPS report establishes RF silence.

#### Required startup behavior

| State | Radio behavior | Evidence to advance |
|---|---|---|
| Power-up, reset or brownout | Hold GP10 `TX_ACTIVE`, GP16 `BPSK_DATA` and GP11 `RX_ACTIVE` low as soon as GPIO control is available. Clear queued RF work and previous permissions. Disable all Y2 Si5351A outputs and verify [register 3](https://www.skyworksinc.com/-/media/SkyWorks/SL/documents/public/application-notes/AN619.pdf#page=17) reads `0xFF`. | Observe the ramp before code runs. Verify GP10 low, CLK0 and CLK1 off and no unintended burst at J9. If disable or readback fails, report mute unverified, keep TX inhibited and stop progression. |
| Muted checks | Verify supplies, clock status and CAN startup. Allow CAN A discovery and status. Wait for the [D04 primary](#d04-dual-ihu-command-authority) with fresh IHU and radio boot IDs. Discovery alone grants no RF permission. | Confirm board and build IDs, profile readback and current authority. Keep any monitor silent. Return to muted checks and discard previous permissions after either peer resets or authority changes. |
| Receive only | Keep GP10 and GP16 low. Enable only CLK1 for the RX LO after lock, verify register 3 reads `0xFD` and keep CLK0 disabled. GP11 drives an indicator. Sample baseband at GP27. | Demonstrate reception with no CW beacon, autonomous identity burst, scheduled downlink, RF heartbeat or RF reply. Block TX through CAN, received packets, saved state and USB diagnostics. CAN status remains available. |

GP10 controls **both** the [U14 AND gate](https://www.ti.com/lit/ds/symlink/sn74lvc1g08.pdf#page=11) and the U13 buffer feeding U11. R35 and R36 are 10 kΩ pull-downs. With valid supply, [U11 selects RF2 (RX) low and RF1 (TX) high](https://psemi.com/pdf/datasheets/pe4259ds.pdf#page=5). These functions share one control signal. Do not count them as independent RF inhibits or assume a valid switch state while rails ramp. GPIO levels, clock readback and LEDs cannot prove the RF level at J9.

#### Firmware gap and remaining decisions

**Engineering A uses the [dedicated Y24 receive-only build](../../firmware/transceiver/engineering_a.md).** It checks both CAN controllers and the muted clock configuration, then enables only the receive clock after a fresh authorized session and successful first health reply. Test mute and reception on the fitted board at J9. Keep all transmit paths inhibited.

**Legacy build warning.** The [IHU UHF startup path](../../firmware/ihu/uhf_startup.h) issues `BD_FIRE` even with `IHU_BOOT_RX_ONLY`. The [radio startup path](../../firmware/transceiver/uhf_startup.h) enters receive after sending CW. Keep these images off the Engineering A stack. The [default build](../../firmware/transceiver/main.c) starts muted but still accepts console TX tests and [on-demand RF requests](../../firmware/transceiver/rf_service.h), including a first-burst identity frame. Disabling the startup option alone is insufficient. [Transceiver 0.41.0](../../firmware/transceiver/releases/0.41.0/README.md) can restore a saved profile, so log active settings after reset. Restored settings grant no TX authority.

**TX remains open.** Define authorization, RF fixture or antenna conditions, output and spectral limits, permitted traffic, power and thermal margin, duty cycle, switching delays, stop behavior on command or link loss, cutoff and recovery before enabling any TX path. Existing [bench timers](../../firmware/comms_transport/uhf_startup_link.h) and schedules do not set D09 limits. Keep [flight inhibit and deployment review](../architecture/inhibit_and_deployment.md) separate.

**Evidence to close D09.** Resolve the [native and command-line discrepancies](#verification-record) against the fitted board. Record both firmware builds and capture rails, GP10, both clocks, CAN A and J9 together on a terminated, instrumented setup. Log the measurement floor and bandwidth. Exercise cold start, reset, lost authority, a clock or CAN fault, stale requests and attempted transmissions across all entry points. Verify that an expected RX signal can be decoded without an RF reply. Record traces and reviewers on **Radio startup**. No TX test is released by these checks.

## External connectors and isolation

Numbers refer to PCB pads. Trace cable orientation at both ends before approving a harness. Matching contact numbers alone cannot establish cable polarity.

| ID | Endpoint | Pin assignment and direction | Hold |
|---|---|---|---|
| SRC-01 | Rev D P1 → EPS J7–J10 | P1.1 `VCC` → input 1 `SOLAR_COMBINED`, P1.2 `GND` → input 2 `GND`. J7 X+, J8 X−, J9 Y+, J10 Y− identify **faces**. Each face has four series modules. All four inputs join in parallel. | D10. S2B-PH-SM4-TB to B2B-PH-K-S. Verify fitted CR1/D1 and reverse margin before parallel use. See Source checks. |
| SRC-02 | 2S pack ↔ EPS J4 | XT30UPB-M pad 1 `GND_BMS_RAW` (−), pad 2 `BATT_RAW` (+). J4 is the pack power entry. R44, 2 mΩ, separates raw return from stack `GND` for sensing. | D10. Verify positive protection near the pack, polarity, J2 current paths and R44 isolation before real cells. |
| SNS-01 | Pack → EPS J2 | BM07B-GHS-TBT. Both versions use 2 `CELL1_RAW` midpoint, 4 `THM_BMS_TS1`, 5 raw return, 6 `THM_BMS_TS2`, 7 raw return. **SDRB-M3 leaves 1 and 3 empty.** The earlier EPS used 1 for raw return and 3 for `BATT_RAW`. Cell and temperature sense only. | D10. Only the earlier board shares pins 1 and 3 with J4. Check tap protection, open J4, mating order and separate group sensors on a simulator. |
| SNS-02 | Charger sensor → EPS J1 | BM02B-GHS-TBT. 1 `THM_CHG_NTC`, 2 stack `GND`. Separate from J2's raw-return sensors. | D10. Independent 103AT-2 candidate. Verify placement, curve and charger response. Keep J1.2 off the raw return. |
| INH-01 | Remove-before-flight (RBF) mechanism → EPS | SW1 interrupts battery permission and SW2 interrupts solar permission. Both are intended to open with the pin inserted. The pack monitor and source-side bias may remain powered. | D10. Prove each cutoff and both together. Measure residual current, backfeed and rail decay. Leave flight credit open. |
| SVC-01 | Probe ↔ EPS J3 | 1 `+3V3` target sense, 2 `EPS_SWDIO`, 3 `EPS_NRST`, 4 `EPS_SWCLK`, 5 `GND`, 6 NC. | D02. Use the board's own supply. Check programmer isolation and return before connecting. |
| SVC-02 | Probe ↔ IHU J12/J13 | J12 node A, J13 node B. Pins 1/2 local 3.3 V, 3/4 GND, 5–8 node-local signals `Pin_9`, `Pin_25`, `Pin_10`, `Pin_24` respectively. JP3/JP4 select stack feed to each node. | D04. Approve the probe cable and supply direction. Never parallel the two local regulator outputs or source the target from two feeds. |
| RF-01 | UHF J9 ↔ antenna or test fixture | 1 `ANT`, 2 `GND`. Y24 half-duplex port. Nominal 435 MHz RX LO and 437 MHz TX carrier. GP10 `TX_ACTIVE` low blocks TX drive and selects RX with valid rails. | D09. Verify muted startup and receive-only operation at J9. TX permissions and timing remain open. |
| CAM-01 | Carrier J4/J5/J6 ↔ cameras 1/2/3 | SFW15R-1STE1LF. Pins 1/4/7/10 GND, 2/3 D0 N/P, 5/6 D1 N/P, 8/9 CLK N/P, 11 enable, 12 NC, 13 SCL, 14 SDA, 15 `3V3_CARRIER`. CSI flows toward the module. | D11. Provisional J4/J5/J6 order is 770/750/780 nm. Verify filters, cable faces, pinout, enable and I²C levels, shared startup and frame timing. |
| AUX-01 | Carrier J2 → fan | 1 GND, 2 switched `5V0_FAN`, 3/4 NC. Pins 3 and 4 have no tachometer or PWM connections. | D11. Fit a 5 V bench fan and spreader. Verify pinout, start with control open, stall demand and cooling. |

For D11 leave J1 empty and fit the cooled Orin Nano 8 GB at J3 after D06 checks. The D05 whole-board examples and D11 local rail test loads cover different configurations. Neither establishes a connector limit.

### D10 source harnesses and inhibits

**18 December 2026 · Ground integration baseline adopted.** D10 covers the split battery harness, four separate panel leads, simulator power limits and both RBF source cutoffs. **Battery operating limits, blocking diode selection and flight inhibit qualification remain open.**

Treat the [Rev B connectors](../../hardware/eps/kicad/power_connectors.kicad_sch) and [Rev D panel](../../hardware/pv_panel/archive/rev_d/README.md) as design evidence. The schematic and PCB exports agree on all 898 EPS and 22 named panel pin assignments. No harness, pack, array or flight inhibit has been qualified. Record the assembly revision, results, traces and reviewers on the **Source checks** worksheet.

**Rev B power paths.** The arrows show intended energy flow. SW1 and SW2 carry enable signals. A voltage at TP10 alone cannot tell which source supplied it.

```text
J4.2 ↔ TP6 ↔ U7 protection FETs ↔ TP8 ↔ Q151/Q152 (SW1) ↔ TP10 ↔ U6 PowerPath
                                                            │
                                                            └→ U15 → TP11 → carrier
J7–J10 → SOLAR_COMBINED → U163 (SW2) → L3 and U5 → VIN_CHG → U6 PowerPath
U6 PowerPath → SYS_PWR_PERMITTED → U3 and U4 → 3.3 V and 5 V
J4.1 ↔ GND_BMS_RAW ↔ R44 ↔ GND
```

#### Battery power and sensing

**Pack harness adopted.** Use the [2S2P MJ1 candidate](../../hardware/eps/design/rev_b_plan.md) for sizing. Require a reviewed pack drawing with welded interconnects, insulated terminals, retention and strain relief. Show both mating faces, pin numbers, polarity, wire size and length, contact, crimp or termination, route, protection and keying on each cable drawing. Check continuity and isolation with sources disconnected. Define a safe connection and removal sequence on the simulator first. Never use RBF as a service disconnect.

| Lead | Harness definition | Release check |
|---|---|---|
| J4 power | Short paired positive and negative leads to a shrouded XT30 socket mate. Protect positive close to the cells. Verify the physical polarity against SRC-02. | Size the fuse for interrupt capability, conductor protection and measured pulse energy. Coordinate with pack protection and every positive tap. |
| J2 cell taps | [JST GH](https://www.jst-mfg.com/product/pdf/eng/eGH.pdf) GHR-07V-S candidate. Earlier EPS pins 1/2/3 sense bottom, midpoint and top. On SDRB-M3 fit only the midpoint on pin 2 and leave 1 and 3 empty. Protect the leads at the pack. | Check tap order, loss of any lead, adjacent shorts, balance current and group-voltage error with the protection in place. |
| J2 temperature | TS1 on 4/5 at the lower series group and TS2 on 6/7 at the upper. Each return ends at its own insulated sensor. | No additional bond to pack negative at the sensors. Verify coverage of both cells in each group and detect a detached sensor during inspection. |
| J1 temperature | GH GHR-02V-S candidate. A third insulated sensor at a thermally representative cell uses its own pair to the charger and stack GND. | Keep J1.2 separate from J2 returns. Compare the three [103AT-2 candidates](https://www.semitec-global.com/products/thermistor_at/) against their actual curve, including open, short and temperature extremes. |

**J2 harness differences.** On SDRB-M3 the midpoint can remain live with J4 unplugged. Leave J2.1 and J2.3 empty. On the earlier EPS only, J2.1 and J2.3 connect directly to J4.1 and J4.2 on the PCB, upstream of the [earlier U7 sense filters](https://github.com/ngrabbs/ember/blob/1d5243a35c7bc9a1761b434bce30033807832f85/hardware/eps/kicad/bms_protection.kicad_sch). Opening J4 or its fuse alone can leave a path through that older harness. Use a current-limited 2S simulator to measure each branch in both directions, including a loose or absent main lead, an open fuse and partial mating. Reject a harness that can power loads through the taps, defeat protection or overheat a sense lead. Revise the interface if necessary. Separately verify R44 (2 mΩ) as the sole raw-to-system return link. Use isolated differential measurements and check structure, USB, SWD and fixture grounds for bypasses.

#### Solar cables and blocking diodes

**Separate panel leads adopted.** Run one labelled two-wire pair per face, [JST PH](https://www.jst-mfg.com/product/pdf/eng/ePH.pdf) PHR-2 candidate at both ends. Wire by cavity number per SRC-01. The S2B panel header and B2B EPS header face different directions. Verify polarity at the EPS end of each cable separately. The four strings join at EPS. Avoid external series links and Y cables. All four positive sockets can be live from a single illuminated face even with RBF inserted.

**Hold parallel operation.** [Rev D](../../hardware/pv_panel/archive/rev_d/pv_panel.kicad_sch) shows CR2–CR5 across individual modules and CR1 (STPS1L30MF) in parallel with D1 (SB140) at the string output. The older drawing omits D1 and specifies different parts. Use one qualified output blocking diode per face and retain the four module bypasses. The diode part number and fitted position remain open. Confirm actual parts, orientation, mounting and leakage before release. A second parallel diode gives CR1 no extra reverse-voltage rating.

At 25 °C and AM1.5, each face is about 22.32 V at 55.1 mA at peak power (1.23 W), with 58.6 mA short-circuit current, before diode and cable losses. The [module data](../../hardware/eps/components/SM141K10TF/SM141K10TF%20DATA%20SHEET%20202105.pdf) give a typical open-circuit voltage of 4 × [6.91 − 0.0174 × (T − 25)] V per face. That is **27.64 V at 25 °C and 32.16 V at −40 °C** before tolerances and transients. A dark or faulted string can expose its blocker to nearly the full combined bus, above [CR1’s 30 V rating](https://www.st.com/resource/en/datasheet/stps1l30mf.pdf). The EPS cutoff is downstream of this path. Require reverse margin at worst case without assuming a fixed forward drop. Check one face at a time, then qualify mixed illumination, reverse current and weak-source startup with protected simulators before combining real panels.

#### Power limits for qualification

**Simulator boundaries adopted.** Use 8.0 V and approximately 0.97 A as nominal charger checks on the simulator only. Start with a current-limited, charge-absorbing 2S simulator, a solar simulator and dummy loads. Use a fixture that limits available fault energy and supports independent group voltages. Keep the module removed and live payload ON inhibited per [D08](#payload-on-conditions).

| Boundary | Basis for the test | What remains open |
|---|---|---|
| Charge and input regulation | [U6](../../hardware/eps/kicad/charger.kicad_sch) is [LTC4162IUFD-L40M](https://www.analog.com/media/en/technical-documentation/data-sheets/LTC4162-L.pdf), fixed 4.0 V per group, **8.0 V nominal** for 2S. R40 charge and R37 input each give 32 mV / 33 mΩ ≈ **0.97 A** at full setting. The input loop can reduce charging to zero while system current continues. | Verify order code, straps, autonomous startup, NTC response, current direction and actual regulation. Reconcile the LADM in the [draft manifest](../../hardware/eps/design/rev_b_bms_commissioning_manifest.json) and the [budget’s 8.4 V and 3.2 A](../../analysis/power/README.md) before use. Neither figure authorizes operation. |
| Combined solar fixture | [Source sheet](../../hardware/eps/kicad/source_protection.kicad_sch) limits the entire fixture to **≤1 A, ≤1 µF raw capacitance and ≤1 µH harness inductance**. Begin below these ceilings. Reserve 60 V for a separately reviewed abnormal test. | Measure installed energy, lead inductance, current under fault, L3 heating and inductance under bias. Verify handover, transient clamping and hot safe operating area. |
| Protected charger input | [U5](https://www.analog.com/media/en/technical-documentation/data-sheets/ltc4364-1-4364-2.pdf#page=3) with R30/R31 targets 1.25 × (1 + 25.8/1) = **33.5 V** at `VIN_CHG`. A high-side estimate using 1.28 V, opposing 0.1% resistor limits and 1 µA feedback current gives **34.40 V**. | Only about 0.60 V remains to U6’s 35 V charging ceiling before drift and overshoot. Demonstrate margin across cold open circuit, source steps and load rejection. Do not use 35 V as a fixture setting. |

**Load and energy.** D02 allocates 4.15 W at the converter outputs. At an illustrative 85% efficiency and 6 V, that is 0.814 A. Adding the [D05](#d05-switched-payload-contacts) 3.312 A lab comparison gives about **4.13 A** before startup peaks. This comparison includes Wi-Fi and a fan. Use this only for load sizing. The U15 rising threshold in D08 can already reach 6.27 V before tolerances and sag. Measure the actual D06 cooled 7 W build without Wi-Fi, including sag, inrush, hot contacts and D07 shutdown reserve. The [orbit model](../../analysis/power/power_budget.py) gives 736 mW average in its lowest case and assumes a 200 mW continuous load. D09’s muted radio can still draw about 735 mW in RF bias alone. Recompute the 24-hour balance and minimum state of charge with measured mode durations, losses and usable capacity at the 8.0 V target.

**Before connecting real cells.** Commission [U7](https://www.ti.com/lit/ds/symlink/bq40z50-r2.pdf) on the simulator. Read back 2S configuration and TS1/TS2 after a power cycle, calibrate both groups and R44 in both directions and verify autonomous protection with the MCU unavailable. Approve cell and pack voltage limits, charge and discharge currents, pulse duration, temperatures, trip delays, recovery, secondary protection and charger-to-pack fault containment. Leave the electrical limits and D08 ON threshold open until measured and reviewed.

#### RBF actuation and recovery

**Bench inhibit policy adopted.** One pin at X+ must open both [normally closed contacts](https://tech.alpsalpine.com/e/products/detail/SPVS320200/). The [two source controls](../../hardware/eps/kicad/rbf_inhibits.kicad_sch) have separate pull-downs. No firmware command can substitute for contact travel. Rev B has no direct position telemetry.

| Simulated contact state | Required behavior with the relevant sources present |
|---|---|
| SW1 open only | R154 pulls the battery enable low. Q151/Q152 must block charge and discharge between `PROTECTED_PACK` and `BATT_PERMITTED`. Solar may still energize downstream nodes. Measure current across the cutoff. |
| SW2 open only | R164 pulls [U163 shutdown](https://www.ti.com/lit/ds/symlink/tps2660.pdf#page=26) low relative to `GND_SOL_RTN`. Block `SOLAR_COMBINED` → `SOLAR_PERMITTED` before L3 and U5. Battery operation may continue. |
| Both open, pin inserted | Remove both feeds without waiting for CAN or a shutdown reply. Confirm no sustained power to the charger or loads after discharge. U7, raw source wiring, U151 and U161 may remain live. Measure residual current from each source. |
| Both closed, pin removed | Essential rails may start autonomously. Keep PB15 low, payload off and RF muted at boot. Follow D04 and D09 for fresh sessions. Apply D07 discharge, minimum off-time and review rules, local EPS clearance when required and a fresh authorized D08 ON request. |

Use current-limited fixtures to test four conditions — no source, battery alone, solar alone and both together. Include single stuck contacts, partial insertion, bounce, reinsertion and external power through debug, USB or the carrier. Check travel with the stack assembled. Capture both enables, source currents, `VIN_CHG`, `BATT_PERMITTED`, `SYS_PWR_PERMITTED`, 5 V, 3.3 V, TP11 and carrier decay. Set residual-current and discharge-time limits from the review. Use D07 for routine stops. Log a forced interruption as potentially unclean. The shared pin can fail both channels together. Leave [dispenser, RF and deployment inhibit credit](../architecture/inhibit_and_deployment.md) open.

### D11 payload assembly and operating power

**Ground baseline adopted 18 December 2026.** Apply the assembly requirements to the proposed Fit 6 carrier with a cooled P3767-0005 in 7 W mode verified at each boot, three IMX296 cameras and J1 empty. Power the payload only for supervised observation runs. The [D06 fabrication hold](#d06-payload-carrier-qualification) and [D08 live ON hold](#payload-on-conditions) remain in force. Record the exact assembly and test evidence on **Payload assembly**. Keep the flight module, any substitutes, flight cooling, 15 W and Super modes, peak limits, ON thresholds and orbital duty cycle open.

#### Module and fitted options

- **Carrier.** Record the [Fit 6 assembly](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/review/ground-prototype/README.md#assembly-review), including hand-installed J2, ground-only R40, grounded Jetson mounts and actual R53 population. Repeat fit and isolation checks with the cooler and the revised J1 position. U14 and U18 now share `MAIN5V_PG_RAW`. U4A indicates that both supplies have released reset. Scope 3.3 V AON and module 5 V separately through ramp, brownout and shutdown. Confirm one clean start. Repeat D06 checks on the actual release files.
- **J3.** Select the [Orin Nano 8 GB development module P3767-0005](https://docs.nvidia.com/jetson/archives/r36.4.4/DeveloperGuide/IN/QuickStart.html). Record the label, serial number, microSD, firmware, image and device tree. Provision boot firmware and media externally. This carrier leaves USB recovery, FORCE_RECOVERY and J3.217 (MODULE_ID) unconnected. Verify 4.75–5.25 V at J3.251–260, native CAN A and D07 shutdown. The [Pi payload build](../../firmware/payload/README.md) and [earlier Nano comparison](../../hardware/payload_compute/design/jetson_module_compatibility_report.md) do not establish compatibility with this carrier.
- **Image.** Start with a standard, non-Super Jetson Linux R36.4.4 configuration adapted to this carrier. Configure 7 W before integration. On each boot log the installed profile and `nvpmodel -q` output before enabling the workload. [NVIDIA’s 8 GB table](https://docs.nvidia.com/jetson/archives/r36.4.4/DeveloperGuide/SD/PlatformPowerAndPerformance/JetsonOrinNanoSeriesJetsonOrinNxSeriesAndJetsonAgxOrinSeries.html) maps mode 1 to 7 W in the standard configuration and 25 W in Super. Standard defaults to 15 W. If the selected profile is missing or wrong, block capture and inference and report the fault. Measure startup before software can check the mode.
- **J2 cooling.** Fit a heat spreader and a compatible 5 V fan for ground tests. [U7](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/kicad/p73_jetson_fan.kicad_sch) switches power with carrier I/O permission. Verify plug orientation, reliable start with control open, startup and stall demand, airflow, temperatures and throttling. Check cooling externally because J2 has no speed feedback. Leave flight cooling open pending a separate thermal review.
- **J1 Wi-Fi.** Leave the card out of the EPS baseline and flight configuration. The [new U6 switch](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/kicad/p40_ground_wifi_m2e.kicad_sch) follows carrier permission through U23. Software idle still permits startup current. Qualify any card separately on the ground, including reset, inrush, idle, transfer, shutdown and backfeed. This grants no RF test authorization.

#### Camera identity and timing

Use the three existing [InnoMaker CAM-IMX296RAW cameras](https://github.com/ngrabbs/koenig_wildfire/blob/main/docs/hardware_setup.md). The provisional filter order matches all 107 triplets in the [EMBER fixture manifest](../../firmware/payload/fixtures/payload_images_20261014/manifest.json). Verify the physical filter and sensor serial on each port before associating frames. Never infer wavelength from Linux enumeration order.

| Carrier and filter | U10 I²C channel | Orin CSI port | J3 pins, N/P for D0, D1 and clock |
|---|---|---|---|
| J4 · cam0 · 770 nm | 0 | CSI0 | 4/6, 16/18, 10/12 |
| J5 · cam1 · 750 nm | 1 | CSI3 | 21/23, 33/35, 27/29 |
| J6 · cam2 · 780 nm | 2 | CSI2 | 22/24, 34/36, 28/30 |

Use one 15-way, 1 mm ribbon per [bottom-contact connector](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/kicad/p61_camera_ffc_interfaces.kicad_sch). Trial length is 50–80 mm. Power down before changing cables. Verify both contact faces, pin 1 continuity, local clock, I²C voltage and pin 11 bias. All three enables have 10 kΩ pull-ups to the same switched 3.3 V rail. Expect simultaneous inrush. [U10](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/kicad/p38_cameras_csi_i2c.kicad_sch) is a [TCA9546A](https://www.ti.com/lit/ds/symlink/tca9546a.pdf) at 7-bit address `0x70`. Select one branch at a time for shared addresses. Each CSI path is direct.

Match the [module pin map](../../hardware/payload_compute/design/Jetson_Orin_Design_Guide_DG-10931-001_v1.5.pdf#page=68) and [NVIDIA lane polarity](https://docs.nvidia.com/jetson/archives/r36.4.4/DeveloperGuide/SD/CameraDevelopment/SensorSoftwareDriverProgramming.html) to the actual sensor lane count. Verify CSI0 D1 inversion if used. Test each port alone and then all three. The [vendor driver](https://github.com/INNO-MAKER/cam-imx296raw-trigger/blob/main/README.md) documents single and dual Jetson setups without hardware trigger support. Require a validated three-camera configuration, frame identities, exposure skew measurements and a reviewed timing tolerance before claiming synchronized capture. Flag missing, stale or mismatched frames as invalid.

#### Payload load cases and operating sequence

Use these **dummy-load comparisons** for the two local converters. The [5 V study](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/FiveVolt.md) includes a 0.36 A fan allowance in the 2.128 A step. Apply the separate 2.64 A stress case to the entire rail. The [3.3 V study](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/ThreeVolt.md) allows 0.30 A per camera, 0.60 A for other loads and reserve, and 1 A extra for a fitted Wi-Fi card. Do not add the earlier D05 load estimate or another fan allowance.

| Comparison | 5 V load | 3.328 V load | Input at 7.2 V | Input at 6.0 V |
|---|---:|---:|---:|---:|
| No Wi-Fi, design step from zero | 2.128 A | 1.50 A | 2.55 A | 3.07 A |
| No Wi-Fi, brief stress | 2.64 A | 1.50 A | 2.97 A | 3.57 A |
| Wi-Fi fitted, brief stress | 2.64 A | 2.50 A | 3.52 A | 4.22 A |

The **Payload loads** worksheet divides the sum of the two output powers by efficiency and input voltage, assuming 85% for each converter and coincident loads. These estimates cover the payload branch only. Add D02 consumption and upstream losses separately for the pack. At 6 V the Wi-Fi case enters [U15’s 4.185–4.815 A test range](https://www.ti.com/lit/ds/symlink/tps2663.pdf#page=7). Actual overlap, current limiting and pulse duration require measurement. The 6 V case represents running sag. A cold start may fail there. Neither the 7 W setting nor these comparisons establish a safe peak, pack rating or ON threshold.

After the applicable D05–D08 and D10 checks pass, start each supervised observation run with a fresh request from the authorized IHU and local EPS checks. Log boot, fan and camera startup, capture, inference, storage writes and shutdown. Keep three raw frames and results locally within a bounded microSD budget. Report compact results over CAN A. Leave the EPS and essential rails on between runs. Switch off only the payload feed under [D07](#d07-payload-shutdown-and-recovery). Keep timed cuts disabled until the reply-to-cut delay is qualified. Then require the matching data-saved reply and the full delay, and record **shutdown unconfirmed**. Preserve operator-only fallback, immediate electrical protection, discharge checks and explicit restart.

Measure energy at the pack from startup through shutdown. Compare repeated boots with grouping observations in one run before fixing cadence. The [lowest modeled harvest](../../analysis/power/power_budget.py) is 736 mW averaged over the orbit in a study that assumes a 200 mW continuous load. D02 estimates about 735 mW in radio bias alone. Require measured 24-hour energy balance, minimum state of charge above 20%, shutdown reserve and thermal recovery before scheduling observations. Keep 15 W, Super and substitute modules outside this baseline.

### D12 CAN traffic and communications capacity

**18 December 2026 · Attended bench baseline adopted.** Reserve a separate path for payload STOP. Keep EPS service available during camera work. The full set of health polls plus one discovery exchange costs **2.133% of CAN A** in the model below. **Authorized RF downlink is zero.** Timing, memory and overload limits are provisional until measured. Use *CAN schedule* for test evidence and *Link budget* for calculations.

#### CAN A routes and priority

Use [D03](#d03-can-a-topology-and-timing) Classical CAN A at 500 kbit/s, standard 11-bit data frames, DLC 0–8. No remote frames, FD or bit-rate switching. Only the [D04 primary](#d04-dual-ihu-command-authority) initiates requests. Keep any monitor listen-only. On transfer, discard outstanding transactions and partial packets, negotiate fresh sessions and recheck deadlines with the replacement. CAN B stays inactive. Service identifiers and v1 packet types occupy separate namespaces.

| Service | Primary → peer | Peer → primary | Use |
| --- | --- | --- | --- |
| Payload STOP · node 4 | `0x690` | `0x691` | Highest active priority. Dedicated transmit queue, receive filters, buffers and worker at the two endpoints. Accepted and final replies share the reply ID. |
| EPS · node 1 | `0x6A0` | `0x6A1` | [D08](#d08-eps-health-and-commands) health and guarded switch control. One EPS transaction at a time. Local protection is independent of CAN. |
| [Discovery](../../firmware/comms_transport/device_registry.h) | `0x700` | `0x701`, `0x702`, `0x704` | Idle only. Target one node. Single DLC 8 each way with version, node, nonce and sender boot. Match node and nonce. Inventory grants no authority. |
| Y24 radio · node 2 | `0x710` | `0x711` | Identity and health. Preserve muted start, then authorized receive only under D09. |
| Routine payload · node 4 | `0x740` | `0x741` | Identity, status, compact checks and results only while powered and ready. Keep images on local storage. |

Reserve and disable LTE discovery `0x703`, loopback `0x712`, LTE `0x720/0x721`, [reverse ping](../../firmware/comms_transport/uplink_ping.h) `0x730/0x731` and the [radio bench block](../../firmware/comms_transport/uhf_startup_link.h) `0x750–0x760`. Its `0x752` radio stop has no payload function.

[Lower identifiers win arbitration](https://www.can-cia.org/can-knowledge/can-cc) when frames contend. A frame already transmitting finishes. In software select STOP first, then an eligible EPS switch at the next free EPS transaction, EPS health, other time-sensitive reports and polls, then diagnostics and discovery. Gate discovery at the sender because its ID outranks routine radio and payload traffic. Allow preemption between frames on different IDs. Never interleave two packets on one ID.

#### Service packets

Keep the [v1 envelope](../../firmware/comms_transport/uart_link.h). The 18-byte header carries magic `45 55` hex, version 1, type, nonzero 32-bit sender boot, origin boot and request number, then a 16-bit body length. Use big-endian integers. Append CRC-16 over header and body (polynomial `0x1021`, initial `0xFFFF`, no reflection or final XOR), COBS encode and append a zero delimiter. Limit normal bodies to **128 bytes** even though the bench codec accepts 240.

Each [CAN fragment](../../firmware/comms_transport/can_fragment.h) carries `0x10` with START bit 0 and END bit 1, the low 16 bits of the request number, a zero-based one-byte index and 1–4 encoded bytes. Fill every non-final frame. Match route, flags, order, token, length, CRC and full session IDs before dispatch. Keep one reassembler per active ID and direction. Discard incomplete packets at the 500 ms inter-fragment gap or earlier transaction expiry. A fragment cannot extend a response deadline.

| Service | Request type | Reply type | Planned body bytes, in order | Meaning |
| --- | --- | --- | --- | --- |
| Existing identity | `0x01`, `0x18` | `0x02`, `0x19` | Existing definitions | HELLO and [firmware info](../../firmware/comms_transport/firmware_info.h). |
| EPS health | `0xA0` | `0xA1` | 4 / 96 | Reserve 96 bytes for D08 controller, pack and charger data with separate ages, validity, fault inputs and commanded state. |
| EPS switch | `0xA2` | `0xA3` | 8 / 8 | [Host simulation only](#offline-switch-exercise). Explicit ON or OFF, never toggle. Report result, reason and commanded state. No remote clear or claim of output readback. |
| Payload STOP | `0xA4` | `0xA5`, then `0xA6` | 4 / 8 / 8 | Accept, then report “data saved, powering off” only on success. Reserve `0xA7`. |
| Radio health | `0xA8` | `0xA9` | 4 / 32 | Boot and self-test status, CAN errors, RF state, inhibit and queue counters. No transmit request. |
| [Payload status](../../firmware/comms_transport/payload_protocol.h) | `0x94` | `0x95` | 0 / 28 | Poll status once. Do not also poll heartbeat `0x96/0x97` each second. |
| Camera check | `0x98` | `0x99` | 0 / 16 or 18 / 34 | Legacy plain or GPS-tagged result. Engineering A permits synthetic host stress only. |

Engineering A uses provisional **CAN service types** for identity, health and STOP. A2/A3 are simulation only. No native ground message IDs are assigned by this table. Review the provisional bench layouts and freeze offsets, units, versioning, flags, rejection codes and test vectors with firmware and [ground dictionary](../../ground/ember/dictionary.json) owners before hardware release. Keep the existing `0x7F` error envelope for correlated rejections including BUSY. Discard malformed traffic without responding.

For direct requests set sender and origin to the primary boot. Carry the expected peer boot in A0, A2, A4 and A8. HELLO, identity and 94 requests have empty bodies. Bind them to the selected peer and check its reply boot. Replies identify the responding boot and echo the full origin and request. Advance the request number and renew the session before reuse. A token, CRC or CAN ACK cannot authenticate the sender. Check D04 authority, current boots, route, expected type and outstanding transaction. Ignore stale or conflicting messages. Return a cached outcome for an identical completed duplicate without performing the action again.

#### Schedule and deadlines

| Activity | Provisional bench rule | Measurement |
| --- | --- | --- |
| Health | Stagger **1 Hz per peer**. Example phases are EPS at 0 ms, radio at 250 ms and ready payload at 500 ms. Skip an occupied routine slot. Never accumulate catch-up polls. | Preserve D08 source ages. EPS health and pack data expire at 3 s and charger conversions at 6.5 s. Invalid required data blocks new ON immediately. Staleness alone never cuts power. |
| Discovery | Idle slot around 750 ms, at most one exchange per 2 s across all nodes. Suppress probes to a known unpowered payload. | Keep the 1 s discovery timeout and 30 s registry aging for inventory only. Re-establish the session after boot change. |
| Pacing | Space consecutive fragments of a packet by 2 ms. Skip missed send slots without a burst. | Timestamp actual frames, including arbitration and driver waits. A 7-frame request and 30-frame reply span about 12 + 58 ms of pacing plus transfer and turnaround. |
| STOP | First request frame on wire within **10 ms**. Validate complete acceptance within **250 ms**. | Start both clocks at the primary’s STOP request, before queueing. Measure first start-of-frame and last validated acceptance at the primary. Service STOP even while a camera job is running. |
| Other short exchanges | Complete control or health reply within **250 ms** from scheduled release or command submission at the primary. | Include queueing, both directions, peer processing and validation. Log a rejection separately from success. |
| Camera check | Separate **12 s** result budget from request submission. One job at a time. | Skip routine payload polling while busy. Continue EPS and radio polls. STOP blocks new work and drains or safely cancels the job. |

**Shutdown boundary.** After validated acceptance, only the first fresh, matching `0xA6` starts the [D07](#d07-payload-shutdown-and-recovery) qualified delay. The final-reply deadline and delay plus margin remain open. A missed deadline invalidates the affected transaction. No acceptance, silence, timeout or late reply permits a cut. Block normal OFF on loss of authority or bus, retain operator-only fallback and immediate electrical protection, and label any qualified timed cut **shutdown unconfirmed**. No automatic restart.

#### CAN load and buffering

Budget [135 bits per frame](https://user.it.uu.se/~wangyi/courses/rts/dvp-rts-08/notes/rtc.pdf#page=4) including intermission, 64 data bits and up to 24 stuff bits. That is 270 µs at 500 kbit/s. Charge short frames the same bound. Through 128 body bytes, the wire size is the body plus 22 bytes. Round up to whole four-byte fragments **per packet**. The largest normal packet takes 38 frames. Discovery bypasses fragmentation.

| Traffic in a one-second window | Frames counted | CAN A time | Utilization |
| --- | --- | --- | --- |
| EPS health | 7 + 30 = 37 | 9.99 ms | 0.999% |
| Radio health | 7 + 14 = 21 | 5.67 ms | 0.567% |
| Payload status | 6 + 13 = 19 | 5.13 ms | 0.513% |
| All three polls | 77 | 20.79 ms | 2.079% |
| Polls plus one discovery pair | 79 | 21.33 ms | **2.133%** |
| Sizing case with one tagged camera exchange, one EPS switch and a full STOP exchange added | 79 + 24 + 16 + 23 = 142 | 38.34 ms | 3.834% |

The last row is an arithmetic stress case. Respect D07 sequencing even when the traffic would fit. Review **5% routine in any rolling second** and **20% total in any rolling 100 ms**. These correspond to 185 and 74 full-budget frames respectively. For example, 37 EPS frames plus 23 STOP frames leave 14 in a 100 ms window. Measure sliding maxima including errors and retransmissions. Defer discovery and background jobs first. Never delay STOP to meet a traffic target.

- **Receive path.** Start with **64 software RX frames at the primary, 16 reserved for control** and at most 48 for routine traffic. Drain continuously into separate assembly buffers. A 23-frame STOP exchange is spread across directions and phases. A reserve alone cannot hold every control transaction. Give STOP independent capacity, including on the Jetson. Maintain separate EPS progress and at most one routine request per peer.
- **Admission.** Reserve space for work, reply and retained result before accepting. Return a correlated BUSY if capacity is unavailable. Replace older periodic samples from the same source. Retain identified events until recorded and flag any gap. Do not silently drop command results.
- **Failure.** Count drops, high-water marks, invalid fragments, bus errors, duplicates, timeouts and missed deadlines by route. On overflow invalidate affected transactions. Mark uncertain actions unknown, reconcile state and require fresh authorization before further action. Never replay a command automatically. On reset or bus-off discard pending work, return to SAFE and establish fresh sessions.

#### RF capacity and delivery

[D09](#d09-radio-implementation-and-rf-startup) allows **zero transmitted records**. Do not enqueue an automatic downlink, reply or beacon. For planning only, use the [1200-baud DBPSK v3 profile](../comms/radio_config.md) with [128 native bytes maximum](../../firmware/transceiver/bpsk_packet.h). The [bridge](../../firmware/transceiver/rf_bridge.h) adds 32 preamble, 4 sync, 7 header, 4 CRC and 16 tail bytes. Airtime in seconds is `8 × (native bytes + 63) / 1200`.

| [Dictionary](../../ground/ember/dictionary.json) example | Native bytes | Air bytes | Ideal seconds |
| --- | --- | --- | --- |
| HEARTBEAT | 38 | 101 | 0.673 |
| SYSTEM_STATUS | 46 | 109 | 0.727 |
| DEVICE_STATUS | 104 | 167 | 1.113 |
| POWER_STATUS or maximum record | 128 | 191 | **1.273** |

A continuous stream of maximum records would carry at most **100.5 native bytes/s** before turnaround, guards, losses and contact gaps. The [native format](../../ground/ember/generate_c.py) already consumes 32 bytes per record. POWER_STATUS has a 96-byte body but describes different data from D08. The current bridge excludes both the new EPS report and payload fire results. Define a versioned mapping and review the RF allowlist before forwarding any new EPS or camera result. Budget compact summaries only. Store images locally.

Track **queued**, **locally transmitted** and **ground received** separately by record ID. Require independent ground evidence for receipt. The existing [radio queue](../../firmware/transceiver/rf_queue.h) has four volatile entries and eight history entries. The [IHU client](../../firmware/comms_transport/uhf_client.h) tracks four. These counts imply no delivery guarantee. Leave TX release, cutoff, duty, contact time and useful pass volume open pending D09 approval, link, energy and thermal measurements.

#### Implementation gaps and qualification

[Engineering A through PR #127](https://github.com/ngrabbs/ember/tree/1aa67eb0050c6b2f43b2afbbb7365c207d748d77/firmware/ihu/engineering_a) supersedes the earlier Feather/Pi comparison for this bench. Use the [integration plan](engineering-a/README.md), [verification matrix](engineering-a/matrix.md) and [bench gates](engineering-a/bench.md). Physical qualification remains open.

| Implemented on this branch of firmware | Evidence still needed |
| --- | --- |
| [STM32 scheduler](../../firmware/ihu/engineering_a/traffic.c) and [FDCAN owner](../../firmware/ihu/engineering_a/board.c) use separate STOP and EPS transactions, 16 control and 48 shared RX entries, staggered polling and explicit rediscovery after failed HELLO. | Measure arbitration, cancellation, traffic and stack margins. Use aligned CAN start-of-frame timestamps for STOP. The UART first TX field records observed completion. |
| [EPS health](../../firmware/ihu/engineering_a/eps_health.md) uses node 1 in Engineering A. The [guarded switch exercise](../../firmware/ihu/engineering_a/eps_power.md) is confined to the host. | Qualify native Rev B firmware separately. Physical ON and OFF stay inhibited. |
| [Y24](../../firmware/transceiver/engineering_a.md) uses a receive-only Pico image. Losing arbitration can drop its session. | Verify receiver mute, CAN response under decode load, both timing profiles, overflow and explicit recovery with TX inhibited. |
| [Jetson](../../firmware/payload/engineering_a.md) uses independent STOP and routine lanes, checked writes and a simulated poweroff by default. | Verify storage and timing on the cooled 7 W assembly. Keep camera commands and automatic cuts disabled. A6 does not confirm halt. |

**Acceptance remains open.** Log exact images, configuration, analyzer trace, synchronized software timestamps and peak memory on *CAN schedule*. Demonstrate each request and response first with switch outputs inhibited. In simulation overlap polls, a long synthetic capture job and STOP, lose a peer, saturate routine traffic, inject malformed and duplicate replies, force overflow, reset and recover from bus-off. Require zero lost control frames and zero missed deadlines under qualified load. In fault tests demonstrate detected loss, bounded recovery, no unintended switching, no replay and no RF transmission. Record any threshold excursion and repeat after correction.

### D13 revision acceptance and sign-off

**18 December 2026 · Draft 0.2 remains in review.** The team can agree on a ground design while measurements remain open. Issue **0.3 for ground design only** after the release checks below. Record separate decisions for fabrication, energization, RF transmission and flight. Every existing hold stays in force until its own evidence is accepted. No owner has signed this revision.

#### Proposed ownership

The [team roster](../../README.md#team) and EMBER team charter inform these assignments. Confirm each role and date with the person concerned. Austin Burris coordinates the ICD as project manager and leads the IHU. William Ball covers EPS and source harnesses. Nick Grabbs leads radio and mediates technical disputes as Chief Scientist. Jacob Timmons covers payload and cameras. Dustin Johnson covers command, telemetry and the ground dictionary. Name the mechanical reviewer for connector fit, harnesses and cooling before those rows are agreed.

| Decision | Proposed lead | Other reviewers whose agreement is needed |
| --- | --- | --- |
| D01 · Stack and bridge | Austin Burris | William, Nick, Jacob, mechanical reviewer to name |
| D02 · Regulated feeds | William Ball | Austin, Nick |
| D03 · CAN A physical link | Austin Burris | William, Nick, Jacob |
| D04 · Command authority | Austin Burris | Dustin, Nick, William, Jacob |
| D05 · Switched feed | William Ball | Jacob, Nick, Austin |
| D06 · Carrier qualification | Jacob Timmons | William, Austin, mechanical reviewer to name |
| D07 · Shutdown and restart | Austin Burris | Jacob, William, Dustin |
| D08 · EPS service | William Ball | Austin, Dustin, Jacob |
| D09 · Radio and RF startup | Nick Grabbs | Austin, Dustin |
| D10 · Sources and inhibits | William Ball | mechanical reviewer to name, Austin |
| D11 · 7 W assembly | Jacob Timmons | William, Austin, mechanical reviewer to name |
| D12 · Traffic and capacity | Dustin Johnson | Austin, William, Nick, Jacob |
| D13 · Revision release | Austin Burris | William, Nick, Jacob, Dustin |

The lead collects evidence and coordinates corrections. Each affected endpoint owner signs for their side of the interface. Add affected reviewers if the scope changes. One person can cover multiple roles. A different person must review the evidence before verification. Keep the evidence producer and reviewer distinct even where one lead owns both ends. Use requirements, calculations and tests to resolve disagreements. Nick handles technical disputes and Austin handles documentation and scheduling. Refer unresolved issues to the faculty advisor. A disputed item stays open.

#### Review and release sequence

1. **Prepare one candidate.** Keep `docs/interfaces/electrical.md` in Git authoritative. Use one editable workbook in the EMBER Teams channel during review. Under September **ACT-12** record the link, a successful teammate edit check, confirmed owners and target dates. Reconcile comments into the text and regenerate or update the workbook without losing the review record. ACT-12 stays open until the team confirms access and assignments.
2. **Freeze the design inputs.** Confirm the reviewed Engineering A source set from [PR #117](https://github.com/ngrabbs/ember/pull/117) includes both node instances, project settings, local libraries and connector evidence. Freeze D01 board order, mating faces, keys, link populations, bridge pin map, returns, isolation and unused positions. A second team member must be able to locate the inputs and reproduce the stack map. Physical fit and continuity still need bench evidence.
3. **Agree on the scope.** Record the candidate revision and commit, applicable D numbers, board revisions, drawings, BOM options, harness and solder links, firmware commits, build settings and dictionary revision. Identify simulated or missing endpoints. Obtain explicit agreement for every in-scope definition from its lead and all affected owners. List each excluded function or unfinished measurement with impact, restriction, named owner, due date and retest. Resolve conflicting definitions before issue.
4. **Record release.** All five leads acknowledge the same scope and holds. Austin checks the sign-off log, records the decision and date, then archives the reconciled workbook, evidence index, exceptions and review record with the immutable Git revision. Link the final revision back to the reviewed candidate. A second reviewer checks the archive. Preserve the prior record. A merge, a vote on a design choice or silence cannot supply a signature.
5. **Verify a named build.** Add serial numbers, fitted parts and jumpers, harness ID, loaded image hashes, instruments, conditions, expected limits, measured results, anomalies and durable trace links. The independent reviewer checks the result against the approved limits. Keep electrical reports and rendered-sheet inspection separate. For D13 verify the archived record and access evidence. Hardware results belong to D01–D12.

Use the workbook’s *Decisions* tab for the confirmed owner, due date and disposition. In *Sign-off* record the signer’s name, date, exact revision or build, scope, outcome and evidence link for each review. One dated review record can cover several rows if it names each decision, signer and outcome for the same revision. Link it from every covered row. Proposed names confer no approval. Use *Release checks* to track restrictions and retests. Add a row for each separate exception. Leave actual results blank until supported.

| Review state | Meaning |
| --- | --- |
| Open | Agreement is outstanding, a conflict remains or a change invalidated the prior review. |
| Agreed | All affected owners accepted the definition for the recorded scope. Outstanding measurements retain their holds. |
| Verified | A second person reviewed passing evidence for that exact scope and configuration. |
| Deferred | Explicitly outside the release scope. Record the restriction, owner, due date and return condition. All required D01 design inputs must be present for 0.3. |

#### Configuration and holds at this review

- **Release blockers.** The Engineering A source merged in [PR #117](https://github.com/ngrabbs/ember/pull/117) at `e05656f`. Record a second reviewer’s reproduction of the [D01 stack and bridge maps](#d01-acceptance-evidence) before issuing 0.3. Owner confirmations, review dates, signatures, ACT-12 access and the frozen evidence index are outstanding.
- **Earlier design identity.** [PR #115](https://github.com/ngrabbs/ember/pull/115) supplies EPS Rev B. [PR #114](https://github.com/ngrabbs/ember/pull/114) merged at `81f9aed`. [PR #116](https://github.com/ngrabbs/ember/pull/116) moved the [carrier project](https://github.com/ngrabbs/ember/tree/0c54a84e95ef41d485b6891c16a04f8ff475eea1/hardware/payload_compute/kicad) to the KiCad directory root. Its 55-file Git tree is `f61100aa64040632628da1478b5fcb5b547e99a1` at both the reviewed `ce25a5a` and merged `0c54a84`. Retain the D06 and D11 evidence with the original revision. The move left that design unchanged.
- **Proposed Fit 6 article.** [PR #126](https://github.com/ngrabbs/ember/pull/126) merged at [`462815a`](https://github.com/ngrabbs/ember/commit/462815af5054fd2e653ffcc666eb37c263f7585c). The carrier KiCad directory tree is `7d87a0d0a23f30ed55efbc88e876499b57db30e1`. PCB SHA-256 is `cf3d578c3b5dcf23e146c16db9238cdd761b945af07d4b3b5ef1f09ecec54b17`. Verify these against the [quote package](https://github.com/ngrabbs/ember/blob/462815af5054fd2e653ffcc666eb37c263f7585c/hardware/payload_compute/review/ground-prototype/README.md) and record the assembled configuration. Reopen affected D01/D05/D06/D07/D11 evidence for the changed copper, grounded mounts, socket placement and paste. Obtain fresh endpoint agreement and independent review. No fabrication, power-up or flight approval carries forward.
- **Fabrication and integration.** Keep EPS and carrier fabrication on hold. Review exclusions and visual discrepancies separately, resolve Y24 parity and assembly questions, check carrier 5 V margin and stack fit, and repeat checks on the release sources. Check mating faces before assembly, then verify fitted continuity and isolation with the stack unpowered.
- **Operation.** D02–D12 retain their individual limits. Keep live payload ON, automatic timed cuts and RF TX inhibited. Battery limits, blocking diode choice and flight inhibits remain open. The cooled 7 W build remains a supervised qualification target. Validate command authority, CAN timing, protection, shutdown and recovery on the actual configuration.

**Changes after review.** Preserve the previous decision and evidence. Record the old and new revisions, reason, affected interfaces and retest plan. Reopen only the affected sign-offs when a design, assembly, firmware, packet layout or limit changes. Require renewed endpoint agreement and independent review of the new evidence. For a path-only change record the identity comparison. A documented exception cannot silently remove a hold.

## September interface crosswalk

Draft 0.2 retains all 13 IDs from the 21 September `EMBER_ICD_and_Actions.xlsx` draft 0.1. PWR-01–03 and BUS-01 are defined above. The nine logical exchanges below share BUS-01. They require no additional stack wires. SW numbers retain their original review meaning and are **not** packet IDs.

| ID | Direction | Electrical dependency and protocol handoff | September references |
|---|---|---|---|
| CTL-01 | IHU → EPS | EPS brings up CAN locally. Send service requests to node 1 on `0x6A0`. Start read-only. Only the authorized IHU may request ON or OFF for both contacts together. Require operator checks and local EPS recheck for ON. Apply D07 for OFF and restart. Fault clearance stays at EPS. | SW-01, D07, D08 |
| TLM-01 | EPS → IHU | EPS node 1 replies on `0x6A1`. Report controller, charger and pack health with separate ages and validity. Poll EPS and pack at 1 Hz. EPS and pack expire at 3 s, charger conversions at 6.5 s. Report PB15 intent only. See D08 for unavailable readings. | SW-02, D07, D08 |
| CTL-02 | IHU → payload | Authorized primary sends STOP on `0x690` using current sessions and request ID. First frame within 10 ms. Use EPS for power. No H1.50 enable. | SW-03, SW-04, D07, D12 |
| TLM-02 | Payload → IHU | Use `0x691` for acceptance within 250 ms and the later data-saved reply. Only the first valid final reply starts the qualified delay. U22 loses power. No halt indication. | SW-05, D07, D12 |
| CTL-03 | IHU → radio | Radio boots muted. Require local checks and a fresh authorized IHU session before RX. No automatic beacon or RF reply. TX inhibited pending D09 authorization and timing. | SW-06, SW-07, D09 |
| TLM-03 | Radio → IHU | Poll health at 1 Hz on `0x710/0x711`. Validate the session, state and inhibit. No H1.16 interrupt or automatic RF reply. | SW-08, SW-09, D09, D12 |
| DAT-01 | IHU → radio | Retain latest housekeeping locally. No RF release. Distinguish queued, locally transmitted and ground received by record ID. | SW-10, SW-11, D09, D12 |
| DAT-02 | Payload → IHU | Use `0x740/0x741` for status and compact identified results. Keep images local. Separate the 12 s camera budget from STOP. | SW-15, D07, D11, D12 |
| DAT-03 | IHU → radio | Plan compact records only. Zero authorized downlink. Verify mapping, backlog, loss and recovery before any future TX release. | SW-15, D09, D12 |

SW-12 (SAFE/recovery), SW-13 (connection test) and SW-14 (verification) apply across the routes. The [bench registry](../../firmware/comms_transport/device_registry.h) selects EPS Rev B at node 1 for Engineering A. Other builds retain the future placeholder. Radio is 2, LTE 3 is inactive and payload is 4. The [fragment definitions](../../firmware/comms_transport/can_fragment.h) assign bench request/reply IDs `0x710/0x711` and `0x740/0x741` to radio and routine payload respectively. Keep node numbers, CAN identifiers and [application messages](../../ground/ember/dictionary.json) distinct. D08 assigns `0x6A0/0x6A1` for EPS requests and replies. Discovery remains on `0x700/0x701` for node 1. Reconfirm the EPS and Jetson implementations. D04 binds IHU roles to hardware identities without assigning new CAN identifiers.

## Open decisions

All items remain open for verification. D01 defines the [ground stack and interconnect](#d01-stack-configuration-and-interconnect). D05 selects [two switched payload contacts](#d05-switched-payload-contacts). D06 identifies the [carrier and qualification sequence](#d06-payload-carrier-qualification). D07 defines [timed shutdown and recovery](#d07-payload-shutdown-and-recovery). D08 adopts [EPS telemetry, CAN A identifiers, command rules, provisional freshness limits and supervised ON conditions](#d08-eps-health-and-commands). D09 selects [Y24 and muted startup followed by receive only](#d09-radio-implementation-and-rf-startup). TX remains open. D10 adopts the [battery and solar harnesses, simulator limits and RBF source cutoffs](#d10-source-harnesses-and-inhibits) for ground integration. D11 selects the [cooled 7 W payload assembly](#d11-payload-assembly-and-operating-power) for supervised observations. Provisional decisions cover [power](#d02-regulated-rail-allocations), [CAN A](#d03-can-a-topology-and-timing) and [IHU authority](#d04-dual-ihu-command-authority). D12 sets the [traffic and capacity baseline](#d12-can-traffic-and-communications-capacity). Use the [D13 ownership matrix](#proposed-ownership) and [review states](#review-and-release-sequence) to record scope, agreement, evidence and retest needs.

| ID | Decision and suggested reviewers | Evidence to close | September action |
|---|---|---|---|
| D01 | **Which stack is being built?** All board owners and mechanical reviewer | Y24 → Engineering A → Rev B → routed carrier. Upper pitches 17.40 mm nominal. Eight-conductor bench adapter and retained 104-position 1U trial. IHU PR #117 merged at `e05656f`. Independently reproduce the map. Verify fit, isolation, termination and sharing. | ACT-09 |
| D02 | **What can each regulated feed support?** EPS, IHU, radio | Continuous current allocations, voltage windows and ripple limits are provisional. Measure the combined stack before assigning peak current, pulse duration and inrush limits. Verify load steps, contact limits, startup order, thermal margin and debug backfeed. | ACT-02 |
| D03 | **Where does CAN A end?** All board owners | [Staged termination and timing](#d03-can-a-topology-and-timing) accepted provisionally. Record the actual interconnect, stubs, termination, polarity and return. Verify radio timing, IHU clock margin, waveforms, errors, power-off loading and recovery. | ACT-03, ACT-09 |
| D04 | **Which IHU commands the stack?** IHU, command and telemetry, radio | Normally A commands and B monitors CAN A. B may replace A only after isolation, reprovisioning and fresh sessions. Cancel prior requests and cuts. CAN B inactive. Record UID and link assignments, demonstrate silent startup and resets, and verify sole authority and no backfeed. | ACT-01, ACT-03 |
| D05 | **One or two carrier power contacts?** EPS, payload, radio | Two routed in PR #114. Verify H2.45 and H2.46 through the fitted bridge to both bucks. Measure current sharing, drop, temperature, startup and reverse flow including the radio tie. Qualify U15 and the load envelope. | ACT-02, ACT-09 |
| D06 | **Which routed carrier is usable?** Payload, EPS | Fit 6 proposed. Retain PR #114 history and recheck C54 and ground-only R40. Hold fabrication for 5 V margin, stack fit and repeat checks. Qualify the assembled carrier in stages through 7 W operation, CAN A, shutdown and three cameras. Record results on Carrier gates. | ACT-09, ACT-11 |
| D07 | **How is shutdown proved?** Payload, IHU, EPS | Timed cut remains unconfirmed. Qualify the delay from the final data-saved reply. Verify operator-only fallback, immediate protection, discharge and explicit restart. Record fault tests, thresholds, margin and approvals. | ACT-06, ACT-10 |
| D08 | **How does Rev B report health?** EPS, IHU, firmware | Interface decisions complete. Verify read-only startup, timing, scaling, pack calibration, stale boundaries, battery-only exception, authorized ON/OFF, reset, replay and local clearance. Record D05–D07 and D10 limits before live ON. Finalize wire format and load under D12. | ACT-04, ACT-07 |
| D09 | **Which radio implementation and RF defaults apply?** Radio, IHU | Y24 and original Pico adopted. Resolve native parity and U1/U4 warnings. Verify fitted headers, JP1/R5 and JP2/R6. Measure muted reset and beacon-free RX with the dedicated image. TX authorization, timing, stop and recovery remain open. | ACT-03, ACT-10 |
| D10 | **Which source harness and inhibits are approved?** EPS, mechanical | All four bench recommendations adopted. Verify cables, J2 tap faults, R44, sensors, protection, cold voltage, load margins, both RBF cutoffs and rail decay. Battery operating limits, blocking diode selection and flight inhibit qualification remain open. | ACT-02, ACT-06, ACT-09 |
| D11 | **Which payload assembly sets the load?** Payload, EPS | Bench configuration adopted. Verify module ID, 7 W profile, cooling, camera mapping and skew, rail peaks, energy and shutdown. Flight hardware, higher modes, ON limits and cadence remain open. | ACT-02 |
| D12 | **What traffic fits the selected bus and link?** Command and telemetry, radio, payload | Engineering A health and STOP implemented. Freeze provisional layouts and qualify the physical endpoints. Verify STOP under camera load, rolling utilization, reply deadlines, queue limits, loss and recovery. Keep TX inhibited. Record evidence on CAN schedule. | ACT-04, ACT-05, ACT-07, ACT-08, ACT-11 |
| D13 | **Who accepts this revision?** Project manager and all five leads | Policy adopted. Keep 0.2 in review. For ground design 0.3, confirm D01 sources, ACT-12 access, owners, dates, endpoint agreements and all five scope acknowledgments. Archive holds and evidence, then independently check the release record. | ACT-12 |

## Verification record

**Fit 6 comparison, 20 December 2026.** All 104 H1/H2 pad assignments on each current board match the table, including local NCs. This comparison of saved PCB nets leaves electrical, visual and physical release checks open.

**Historical baseline.** KiCad 10.0.0, 18 December 2026 with the IHU rechecked on 19 December. Payload uses PR #114 at `ce25a5a`. EPS uses [PR #115](https://github.com/ngrabbs/ember/pull/115) at `f9fc287`. Radio and PV use the files inspected at `f9da935`. The IHU uses the [PR #117](https://github.com/ngrabbs/ember/pull/117) merge commit `e05656f`. Its root schematic SHA-256 starts with `98d62f63b98c` and the shared node sheet with `bf9d83fa0649`. The PCB SHA-256 prefixes below identify the inspected snapshots. Rerun checks if the files or assembly change.

**Electrical evidence.** I repeated the comparison of schematic XML netlists and PCB GenCAD exports for all four stack boards at `e05656f`. The exported assignments match the reviewed snapshots. After translation and rotation, all 104 pad centers per board match the diagram within 0.001 mm in the CAD data. This measures agreement in CAD coordinates only. All 44 locally attached H1/H2 pads across the four boards match their exported schematic net names. The radio XML omits its other 90 stack positions. The PCB marks those unconnected and the connector drawing shows no-connect crosses. The other three boards export all 104 positions. The [IHU contact comparison](https://github.com/ngrabbs/ember/blob/e05656f317642483a16f9b01b68eccd311dfa0d8/hardware/ihu/kicad/verified-contacts.csv) also agrees for IHU, EPS and radio.

The checks below used the saved layouts with schematic parity enabled. EPS and the carrier also passed a second DRC with zones refilled in memory. Counts separate active rule findings from opens, parity reports and exclusions. Existing project severities and ignored checks apply. No source file was saved by these checks.

| Design | PCB SHA-256 prefix | ERC errors / warnings | DRC errors / warnings | Opens | Parity | Excluded findings |
|---|---|---|---|---|---|---|
| EPS B | `9a8a5df7d70f` | 0 / 0 | 0 / 0 | 0 | 0 | 3 ERC |
| IHU A | `85d08bb6a462` | 0 / 0 | 0 / 0 | 0 | 0 | None |
| UHF | `e969c80d28f6` | 40 / 2 | 0 / 1 | 0 | 199 | 5 DRC |
| Payload | `d850a3a86a08` | 0 / 0 | 0 / 0 | 0 | 0 | 1 ERC |
| PV D | `0dd0df313eed` | 0 / 0 | 0 / 0 | 0 | 0 | None |

- **Payload.** All 913 schematic pin assignments at `ce25a5a` match the PCB after normalizing an escaped slash. All 484 H1/H2 and J1–J6 assignments and the 104 stack positions agree with the D06 checkpoint at `636eda4` (911 pins, PCB `dca6d5805126`). The [3.3 V revision](https://github.com/ngrabbs/ember/blob/ce25a5aa72e3212c89fae6219932fde308b46fa6/hardware/payload_compute/ThreeVolt.md) removes R29, changes R42 and the reset connections, replaces U6 and adds C66. C54 remains installed in the design. H2.46 is the only stack assignment changed from `f9da935`. The 499 opens, seven ERC errors and 12 DRC errors belong to the old board (`fb14cae307f2`). The retained ERC exclusion concerns unused U19.7 (PG) grounded per [TI’s pin table](https://www.ti.com/lit/ds/symlink/tps22990.pdf#page=3). CAN A uses separate physical and logic classes. The exported CSI and PCIe data and clock pairs have separate project rules. Verify fabrication geometry independently.
- **Radio.** All ten [Y24 source hashes](../../hardware/comms/releases/review_20261004_1100/evidence/source-hashes.json) match the working KiCad files. The [archived native netlist](../../hardware/comms/releases/review_20261004_1100/evidence/transceiver.net), PCB export and [firmware pad fixture](../../firmware/transceiver/tests/fixtures/pads-all.json) cover the same 567 pads. The native comparison agrees electrically after mapping `Net-(U5B-+)` to `RX_AMP_IN`, `Net-(C72-Pad2)` to `VREF_RX` and reversing the two terminals of nonpolar R39. Exact pin parity remains open. The [archived native ERC](../../hardware/comms/releases/review_20261004_1100/evidence/native-erc.rpt) reports zero errors and two U1/U4 library mismatches. Current CLI ERC adds 40 dangling wires. Its XML includes only 330 assignments, all matching the PCB. DRC reports 199 parity warnings, one silkscreen warning and five excluded courtyard overlaps. Both JP1/R5 and JP2/R6 links appear in the native netlist and PCB but their intermediate nets are absent from the CLI XML. Repeat native checks before synchronization. Of the 45 [manifest entries](../../hardware/comms/releases/review_20261004_1100/manifest.json), 44 match. Only the archive README changed in [documentation cleanup](https://github.com/ngrabbs/ember/commit/f5b5be6).
- **EPS.** All 898 schematic pin assignments match the PCB and the previous D08 review. The [new L2 and L3 parts](../../hardware/eps/rev_b/README.md#combined-inductor-trial) leave the D08 interfaces unchanged. During qualification check 5 V startup, ripple and load response with L2, solar fault-current margin with L3 and both inductor temperatures. Existing exclusions cover U6 switch pins and U7 FUSE/BTP_INT connections. Review the [board holds](../../hardware/eps/rev_b/README.md) separately. The [PV](../../hardware/pv_panel/archive/rev_d/README.md) recovery record also flags conflicting legacy diode choices.

**Rendered sheets.** I inspected page views and detail crops for 45 rendered pages (15 EPS, 3 IHU, 8 UHF, 18 payload at `ce25a5a` and 1 PV). On 19 December I rechecked the IHU root first-power note and both node sheets, including the TCAN337GDR pin labels, no-connect marks and pull-down options. All three page renders and their detail views from the merge match the reviewed images. On EPS, only pages 5 and 6 changed in PR #115. I rechecked both pages and the updated L2 and L3 ratings in detail. On the carrier I rechecked the four renders that changed since `636eda4` at page and detail scales. Sheet 3 shows the Wi-Fi switch and timing capacitor. Sheets 13–15 show the shared power-good path. The other 14 renders match the prior review. On Y24, the `TX_ACTIVE` and `RX_ACTIVE` labels crowd J6.14/15. The UHF Connectors sheet still describes I²C, SPI and COMMS_IRQ on H1 despite the drawn CAN pairs. The carrier CAN and startup notes still use U2701, R2705, J3301 and U105. Use the connected symbols U22, R53, J3 and U17 respectively. EPS branch notes use U1100 for U13. Correct those callouts at the next respective drawing revision. The [earlier pin proposal](../../hardware/payload_compute/design/payload_carrier_pinmap.md) and [IHU control proposal](../../hardware/ihu/design/interfaces.md) describe other designs. The routed carrier has no STM32 supervisor, discrete H1.50 permission or alternate CAN locations.

**Recheck after a change.** Export the active root with `kicad-cli sch export netlist --format kicadxml` and the matching board with `kicad-cli pcb export gencad`. Compare by connector reference and physical pad, then resolve each CAN leg to its transceiver pin. Check the solder-link population separately. Run `kicad-cli sch erc` and `kicad-cli pcb drc --schematic-parity --all-track-errors`. Review the new rendered sheets, record board hashes and update the affected decisions and workbook. Maintain the original interface IDs.

**Still unverified.** No assembled stack, harness, powered measurements, fault injection, RF test or physical fit check was performed for this revision. The review covers interface assignments and visible discrepancies. It does not grant fabrication, power-up or flight approval.
