# EMBER

**Emission Monitoring for Burn Event Recognition** is a Mississippi State ECE
capstone project building a CubeSat-class wildfire detection instrument and
ground station. Its narrowband cameras look for the potassium emission
signature of flaming vegetation.

## System at a glance

The ground engineering design stacks four boards from the antenna toward
the base. The **Y24 radio**, **Engineering A housekeeping computer (IHU)**,
**Rev B power system (EPS)** and **Fit 6 Jetson carrier** share CAN A.
The IHU coordinates commands and health checks. The EPS distributes power.
The Jetson processes camera images locally.

[Subsystem interface overview](docs/interfaces/subsystem-overview.md) ·
[Board order and pin map](docs/interfaces/stack/pinout.svg) ·
[Printable diagrams](docs/interfaces/stack/EMBER-stack.pdf) ·
[Offline viewer](docs/interfaces/stack/EMBER-stack.html) ·
[Electrical ICD](docs/interfaces/electrical.md)

![Four-board stack from radio to payload. CAN A connects all four. EPS supplies 5 V to IHU and radio, 3.3 V to the radio and a separate switched feed to the carrier.](docs/interfaces/stack/four-board.svg)

**Qualification is open.** EPS Rev B and Fit 6 fabrication remain on hold.
The [bench procedure](docs/interfaces/engineering-a/bench.md) starts with
unpowered inspection. Physical payload switching, automatic power cuts,
CAN B traffic and RF transmission remain disabled.

## Hardware and firmware

| Subsystem | Ground design | Integration status |
|---|---|---|
| [UHF radio](hardware/comms/releases/Y24-order-record.md) | Y24 with the original RP2040 Pico | The [Engineering A receiver](firmware/transceiver/engineering_a.md) boots muted and requires authorization for receive only. Assembly and RF checks remain open. |
| [Housekeeping](hardware/ihu/kicad/README.md) | Engineering A with two STM32G0B1 nodes | [One application, separate UID assignments](firmware/ihu/engineering_a/README.md). By default A commands and B listens. Role changes require isolation and manual reprovisioning. Select `IHU_TARGET=engineering_a` explicitly. |
| [Electrical power](hardware/eps/rev_b/README.md) | EPS Rev B with a local STM32, charger and battery monitor | [Read-only health](firmware/ihu/engineering_a/eps_health.md) uses a simulated peer for host testing. Native EPS firmware and hardware qualification remain open. |
| [Optical payload](hardware/payload_compute/review/ground-prototype/README.md) | Fit 6 carrier, cooled Orin Nano 8 GB at 7 W and three IMX296 cameras | [Jetson health and STOP](firmware/payload/engineering_a.md) default to simulated poweroff. The carrier is at the quote stage. |
| [Solar panels](hardware/pv_panel/README.md) | Rev E on +Y for RBF access and Rev E.1 on the other three faces | Both candidates await release. Parallel operation and charging remain on hold. |
| [Mechanical assembly](hardware/mechanical/PUBLIC-ASSEMBLY.md) | Public 1U fit model with a retained bridge below the EPS | Nominal placement study. Verify connector engagement, mounting and cooling on the actual assembly. |
| [Ground station](ground/README.md) | Separately powered Raspberry Pi 5, LibreSDR and Yamcs | [Ground releases](ground/releases/README.md) include [EMBER ground 1.9.1](ground/releases/yamcs-flight-1.9.1.json). Engineering A has no authorized RF downlink. |

### Other bench configurations and versions

For [BQ-02](docs/interfaces/engineering-a/bench.md#bq-02--primary-alone), a
[dedicated CAN Feather](firmware/eps/bench_peer/README.md) is the only peer
for IHU A. It simulates read-only EPS health on an isolated fixture.

The [earlier system diagram](docs/architecture/ember-system.svg) and its
[diagrams.net source](docs/architecture/ember-system.drawio) describe the
RP2040 IHU and Raspberry Pi bench. Keep these configurations separate when
selecting firmware or wiring a fixture.

| Hardware | Recorded bench version or test | Development reference |
|---|---|---|
| [RP2040 CAN Feather](hardware/ihu/README.md) with Rev A EPS charger readout over I²C | [IHU 0.32.0](firmware/ihu/releases/0.32.0/README.md) | [IHU 0.34.0](firmware/ihu/VERSION) · Feather remains the default build target |
| [Standalone LC3103 STM A](firmware/ihu/stm32/README.md) | [December 8 bench test](firmware/ihu/stm32/README.md#december-8-bench-results) | Standalone target only |
| [Earlier Pico radio firmware](hardware/comms/README.md) | [Transceiver 0.41.0](firmware/transceiver/releases/0.41.0/README.md) | [Transceiver 0.41.0](firmware/transceiver/VERSION) · use the dedicated receiver above for Engineering A |
| [Pi 4 three-camera rig](https://github.com/ngrabbs/koenig_wildfire) | [Payload 0.7.1](firmware/payload/README.md) | [Payload 0.8.0](firmware/payload/VERSION) |
| [Walter LTE-M bench](ground/lte/README.md) | Walter MCU 0.8.0 and Walter 0.3.0 | [LTE firmware](firmware/README.md#walter-lte-bench) |
| [Experimental S-band transmitter](hardware/payload_exp_sband_tx/README.md) | Separate FPGA bench | [FPGA designs](hardware/payload_exp_sband_tx/fpga/README.md) |

[Hardware directory](hardware/README.md) · [Firmware guides](firmware/README.md) ·
[Radio guide](docs/comms/README.md) · [System architecture](docs/architecture/README.md)

## Team

Austin Burris (Housekeeping), William Ball (Power), Nick Grabbs
(Communications), Dustin Johnson (Command & Telemetry), and Jacob Timmons
(Payload).

Advisors are Dr. Dillon Boyd and Dr. Keith Koenig.
