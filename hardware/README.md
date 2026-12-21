# Hardware

[Documentation home](../README.md)

[Subsystem connections](../docs/interfaces/subsystem-overview.md) · [Electrical ICD and stack pinout](../docs/interfaces/electrical.md) · [Open interface decisions](../docs/interfaces/electrical.md#open-decisions)

| Board or instrument | Start here |
|---|---|
| Mechanical structure | [1U assembly and parts](mechanical/README.md) |
| Electrical power | [EPS](eps/README.md) |
| Solar panel | [PV panel](pv_panel/README.md) |
| Housekeeping computer | [IHU](ihu/README.md) |
| UHF radio | [COMMS](comms/README.md) |
| Jetson compute carrier | [Payload compute](payload_compute/README.md) |
| Optical instrument | [Payload repository](https://github.com/ngrabbs/koenig_wildfire) |
| Experimental S-band transmitter | [S-band payload](payload_exp_sband_tx/README.md) |

The Jetson carrier and the Raspberry Pi camera setup are distinct development
configurations. Use the board's design and release records for the applicable
revision, bring-up procedure, and measured results.

## Shared conventions

- [KiCad schematic policy](conventions/kicad_schematic_policy.md) and [net naming](conventions/net_naming.md)
- [Fabrication rules, stackup, and impedance](conventions/kicad_jlcpcb_design_rules.md)
- [RF layout](comms/design/rf_layout_guidelines.md)
