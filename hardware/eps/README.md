# Electrical Power System (EPS)

## Rev B SDRB-M3 engineering model

[Open the KiCad project](kicad/eps_rev_b.kicad_pro) · [Review guide](rev_b/README.md) · [View the schematic](rev_b/review/eps_rev_b.pdf)

The frozen ground demonstration design uses CAN A on H1.1/3. It switches SDRB power on H2.43/44 and payload power on H2.45/46 independently. Use the [SDRB-M3 harness map](rev_b/README.md#pack-and-panel-harnesses) for J1, J2 and J4. The [fabricated Rev A project](https://github.com/ngrabbs/ember/tree/55591b4a1599b31d440187ffddfc464a546c7447/hardware/eps/kicad) is available in Git history. Rev B awaits design review and bench validation.

## Earlier architecture studies and Rev A

2026-10-23 recovery checkpoint: [latch correction, source-short slew limiting and MOSFET survival screening](design/rev_b_5v_latch_and_mosfet_survival.md). This is a development study; physical/hot-SOA qualification and Rev B integration remain open.

**Configuration review pending, 2026-10-04.** This older architecture record
uses a TPSM5D1806 regulation target; the [Rev A bring-up plan](bringup/phase1_validation.md)
describes the TPS62933 hardware. Keep revision-specific
parts and validation claims separate until reconciled; this page does not
establish the currently assembled regulator or a completed rail qualification.

## Purpose

This directory tracks EPS architecture, interfaces, implementation status, and
bench validation for the modular CubeSat platform.

## Architecture Snapshot

- Energy source: SM141K10TF solar panels; documented Rev A arrangement is four series modules per face, with four faces in parallel
- Storage: 2S2P LG MJ1 18650 Li-ion battery pack
- Charge control: LTC4162 with MPPT and I2C telemetry
- Rev A regulation: two TPS62933F buck stages for 5 V and 3.3 V, as recorded in the release BOM

An earlier Rev B study proposed independent pack protection, hardware RBF/deployment source
isolation, an STM32 supervisor, and CAN A/B. Parts, fit and acceptance remain
under development; the older TPSM5D1806 overview is not the fabricated baseline.

Current hardware emphasis is charger and source-path bring-up. Integrated rail
distribution and finalized subsystem current budgets are still in progress.

## Documentation Map

- Earlier revision draft: [`Rev B architecture and implementation plan`](design/rev_b_plan.md)
- Implementation handoff: [Rev B provisional BOM and schematic checklist](design/rev_b_bom_and_schematic_checklist.md)
- Architecture and rationale: [`hardware/eps/design/overview.md`](design/overview.md)
- Electrical and logical interfaces: [`hardware/eps/design/interfaces.md`](design/interfaces.md)
- Bench bring-up and acceptance criteria: [`hardware/eps/bringup/phase1_validation.md`](bringup/phase1_validation.md)
- Draft controller symbols and footprints: [candidate library notes](libraries/README.md)
- [Rev A datasheet source](datasheet/eps_datasheet.md)
- KiCad source: `hardware/eps/kicad/`
- Vendor parts and reference assets: `hardware/eps/components/`

## Status Summary

- Fabricated: Rev A with LTC4162 and TPS62933F stages; current assembly includes documented bench rework
- In progress: Rev B routed board review, charger diagnosis, MPPT characterization and rail validation
- Open items: verified thermistor charging, independent protection, all-source
  RBF shutdown, measured current/energy budgets, mechanical fit and qualified release package

## Directory Structure

```plaintext
hardware/eps/
├── README.md
├── design/
│   ├── overview.md
│   └── interfaces.md
├── bringup/
│   └── phase1_validation.md
├── kicad/     (active Rev B project)
├── rev_b/     (review materials and history)
├── releases/
└── components/
```
