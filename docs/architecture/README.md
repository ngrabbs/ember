# Architecture

Start with the [system overview](../../README.md#system-at-a-glance).
The [subsystem interface overview](../interfaces/subsystem-overview.md)
traces power and CAN through the four boards, identifies the harnesses and
compares the bench configurations.

- [Electrical ICD](../interfaces/electrical.md) controls contact assignments,
  limits, startup, shutdown and [open decisions](../interfaces/electrical.md#open-decisions).
- [Public 1U fit study](../../hardware/mechanical/PUBLIC-ASSEMBLY.md) shows the
  physical layout and the assumptions behind its clearances.
- [Engineering A qualification](../interfaces/engineering-a/README.md) separates
  simulated results from physical measurements.

The [older system diagram](ember-system.svg) and [editable source](ember-system.drawio)
show the RP2040 IHU, Pi 4 payload and optional Walter bench path. Use the
[Engineering A pin map](../interfaces/stack/pinout.svg) for the current stack.
