# EMBER IHU • Engineering A

Open [stm32g0b1-dev-board.kicad_pro](stm32g0b1-dev-board.kicad_pro) in KiCad 10. Keep the root basename for existing project instances and keep the shared node.kicad_sch sheet with the project. This STM32G0B1 derivative supersedes the RP2040 assumption for this engineering build. Legacy firmware and interface proposals remain separate.

## Assembly decisions

**First stack power-up — fit JP3 only. Leave JP4, JP1 and JP2 open.** The dual-node marking on the PCB describes the final assembly. Change the insulated wire links only with power removed and the rails discharged. These are two-hole solder links, supplied open. Isolate alternate feeds, including programmer power. Check link continuity, current and regulator temperature on a current-limited supply before stack use.

| Stage | JP3 (A) | JP4 (B) | Required behavior on CAN A |
|---|---|---|---|
| First stack start | Fitted | Open | Verify B's rail is off. A starts silent, checks its provisioned UID and enters SAFE. Use a separate active peer for acknowledgements. |
| B qualification off the live stack | Open | Fitted | Provision B as monitor. Verify FDCAN1 bus monitoring and recessive TXD at J4.7 during cold start, reset, loss of A and attempted transmissions. Require no frames, acknowledgements or dominant error flags from B. |
| Dual-node stack after B passes | Fitted | Fitted | A alone commands. B listens only. Compare J8.7 (A) and J4.7 (B) with the bus trace. A missing or mismatched role must leave the node silent. |

Neither a timeout nor opening JP3 promotes B. For manual replacement, power down, isolate A and check for backfeed and a passive bus. Retire A's authorization before explicitly provisioning B as the sole primary. Discard prior commands and permissions and establish fresh peer sessions. Follow the electrical ICD D04 transfer procedure.

- **CAN transceivers.** U7/U8 on A and U3/U4 on B use [TCAN337GDR](https://www.ti.com/lit/ds/symlink/tcan337g.pdf#page=4). Pin 5 is the unused open-drain FAULT output. Pin 8 is S, high for silent mode, with an internal pull-down. Leave R49/R50 and R46/R47 unpopulated. Neither MCU drives S. Firmware must enforce silence before enabling the CAN controller.
- **Termination.** Keep JP1/R43 and JP2/R44 open on this intermediate board. Terminate CAN A at the radio and the far end only. Use the EPS plug initially, then replace it with carrier R53 when the extension is installed and checked. Keep CAN B inactive with both FDCAN2 transmit lines recessive.
- Use two Samtec ESQ-126-39-G-D headers with sockets facing up and tails below. H1 is the inner connector. H2 runs along the short board edge. Check the square pad and pin 1 marks before soldering. PCB top-face spacing is 17.40 mm on each side of the IHU. Establish actual standoff dimensions with the seated boards.
- PTH prototype area consists of 44 independent strips, each six holes across on both faces. No strip is a supply rail. The old LibreCube output selector matrix R1–R42 and stack UART breakout J1 are absent. The node breakout, programmer and status circuits remain available.

## Stack connections

| Contact | Local use |
|---|---|
| H1.1, H1.3 | CAN A low, high |
| H1.2, H1.4 | CAN B low, high |
| H2.25, H2.26 | Common EPS +5V input to JP3 and JP4 |
| H2.29–32 | Ground |
| H2.27, H2.28 | Passive stack +3V3 transmission only |
| H2.45, H2.46 | EPS switched payload feed passes through independently of H2.43 and H2.44 |
| All other contacts | No local tap, including H1.25/26 and H1.50 |

The [contact comparison](verified-contacts.csv) uses physical pad numbers. NC denotes no local electrical connection. Stack-through contacts still connect vertically. The IHU does not parallel its two local 3.3 V outputs with stack +3V3. The EPS and radio provide no stack I²C or SPI path in this revision.

The local library reuses EPS footprints and references the [shared Samtec STEP model](../../comms/kicad/lib/3dmodels/ESQ-126-39-G-D.step). Keep the hardware tree intact for 3D export. The H1 and H2 centers are (137.4275, 52.6400) and (137.4275, 47.5600) at +90°. All four plated holes follow the transceiver pattern. Confirm screw-head clearance, edge seating and solder access on actual parts.

## Verification on 19 December 2026

KiCad 10.0.0 reported zero ERC errors or warnings, zero PCB DRC findings both as saved and after zone refill, zero unconnected items and zero schematic parity findings. All 382 named pin assignments agree between the schematic and board. Compared with `c7169ca`, only the generated names for FAULT and S changed, affecting 12 pin entries. The 104 header positions and their net assignments are unchanged. No copper geometry or rule settings changed.

The rendered root sheet and both node instances were checked for the first-power note, transceiver pin labels and connections. The inherited A4 layout and component fields remain development drawings. Review sourcing, physical fit, termination, power-up and firmware behavior before hardware release. Bench qualification remains open.

## Provenance

Derived on 18 December 2026 from the locally modified LibreCube LC3103 working copy based on commit 0f55edab8a0d65fde8c97741c66333bc7242820c. [Source hashes](upstream.sha256) identify the exact input files. Changes include connector, mounting pattern, node feed, bus allocation, routing, prototype net assignments, schematic labels, silkscreen and DRC cleanup. Retain the [upstream attribution](CONTRIBUTORS.txt) and [CERN-OHL-W-2.0 license](LICENSE.txt).
