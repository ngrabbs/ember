# EMBER IHU • Engineering A

Open [stm32g0b1-dev-board.kicad_pro](stm32g0b1-dev-board.kicad_pro) in KiCad 10. Keep the root basename for existing project instances and keep the shared node.kicad_sch sheet with the project. This STM32G0B1 derivative supersedes the RP2040 assumption for this engineering build. Legacy firmware and interface proposals remain separate.

## Assembly decisions

- Use two Samtec ESQ-126-39-G-D headers with sockets facing up and tails below. H1 is the inner connector. H2 runs along the short board edge. Check the square pad and pin 1 marks before soldering. PCB top-face spacing is 17.40 mm on each side of the IHU. Establish actual standoff dimensions with the seated boards.
- Fit insulated wire straps across **JP3 for node A and JP4 for node B** for a dual-node assembly. Both are two-hole solder links. A bare PCB has open links. The upstream test-point footprints do not include headers or shunts. Do not apply a second feed through a programmer. Confirm link state, regulator current, dissipation and startup on a current-limited bench supply before stack use.
- JP1/R43 and JP2/R44 provide optional CAN A and CAN B termination. Leave links open unless this PCB is an electrical endpoint. Confirm end-to-end bus topology with the actual payload harness. The two node processors and two transceivers per bus retain their upstream connections. Firmware must use distinct node identities.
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

## Verification on 18 December 2026

KiCad 10.0.0 reported zero ERC errors and warnings, zero PCB DRC findings after zone refill, zero unconnected items and zero schematic parity findings. All 104 contacts were checked against the intended XY and net mapping. A comparison with the initial working copy found unchanged net names at retained node pins. The four-way junction check was raised to error. No DRC rule was relaxed. The inherited local A4 layout and component fields remain a development drawing. Review part sourcing, physical interfaces, termination, power-up and firmware before hardware release.

## Provenance

Derived on 18 December 2026 from the locally modified LibreCube LC3103 working copy based on commit 0f55edab8a0d65fde8c97741c66333bc7242820c. [Source hashes](upstream.sha256) identify the exact input files. Changes include connector, mounting pattern, node feed, bus allocation, routing, prototype net assignments, schematic labels, silkscreen and DRC cleanup. Retain the [upstream attribution](CONTRIBUTORS.txt) and [CERN-OHL-W-2.0 license](LICENSE.txt).
