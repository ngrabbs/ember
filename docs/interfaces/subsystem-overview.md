# EMBER subsystem interfaces

The **internal housekeeping unit (IHU)** coordinates the stack over CAN A.
The **electrical power system (EPS)** supplies the other boards. A CAN
request and the voltage at a load are separate observations.

[Stack and service map](#stack-and-service-map) ·
[Power](#power-distribution) · [Cables](#external-connections) ·
[Bring-up](#startup-and-shutdown) · [Owners](#ownership-and-evidence)

**Ground design under review.** The [electrical ICD](electrical.md) is
authoritative. These diagrams use Draft 0.2 and the
[design files at 9404283a](https://github.com/ngrabbs/ember/tree/9404283a42e8b4bcce4653bb10bc3e13ec0bb803).
The arrows show design intent. Physical EPS switching,
automatic cuts and RF transmission remain inhibited. Start with the
[unpowered inspection](engineering-a/bench.md#bq-01--unpowered-configuration).

[Print both sheets](stack/EMBER-stack.pdf) ·
[Compare configurations](stack/EMBER-stack.html)

Download the HTML file and open it locally to switch between the four-board
design, three-board bench, isolated carrier fixture and numbered contacts.

Use the [electrical ICD workbook](EMBER-Electrical-ICD-v0.2.xlsx) for
contact checks, decisions and sign-off. **Interconnect** separates the
eight-wire EPS adapter, 104-position fit trial and six-wire BQ-06 fixture.
**Bench stages** lists the prerequisites for each setup. Follow the
[ICD](electrical.md#d01-stack-configuration-and-interconnect) for wiring
and use the [manifest](engineering-a/manifest.md) and
[report](engineering-a/report.md) for each run.

## Stack and service map

![From the antenna to the base, the radio, dual IHU, EPS and Jetson carrier tap the same CAN A pair. The EPS sends regulated power up and switched battery power down.](stack/four-board.svg)

Of the 104 positions on the two headers, 14 have assigned stack functions.
H1 is inboard and H2 runs along
the edge. Sockets face the antenna and tails face the base. The two upper
board spacings are nominally 17.40 mm between PCB top faces. The
[1U fit study](../../hardware/mechanical/PUBLIC-ASSEMBLY.md) models a lower
bridge, simplified parts and an EPS fit variant. The bench uses a supported
carrier and a cable. Actual clearance and retention still need verification.

![Public 1U model with the four boards and lower bridge labeled, the CAN A service identifiers and all 104 H1 and H2 positions viewed from the socket side.](stack/pinout.svg)

Read [physical pad numbers](electrical.md#stack-contacts) from the socket
side. The tail view is mirrored. A contact can pass through a board even
when there is no local circuit connection.

### Communication

- **CAN A** uses H1.1 low and H1.3 high. Four boards share one linear
  trunk with five transceivers because the IHU has two. Use Classical CAN
  at 500 kbit/s with 11-bit IDs and 0–8 data bytes. The 87.5% sample point
  remains a bench target.
- **CAN B** uses H1.2 low and H1.4 high on the radio and IHU only. It stays
  inactive. Both JP2 links stay open. It provides no automatic failover.
- **Board-local buses** connect the Pico to its radio controllers over SPI,
  the EPS to its sensors, and the Jetson to its cameras. The IHU requests
  health over CAN A. Images remain on the Jetson.

| CAN A service | Primary sends | Peer replies | When used |
|---|---|---|---|
| Payload STOP | `0x690` | `0x691` | Highest priority. Acceptance and data saved are distinct replies. |
| EPS, node 1 | `0x6A0` | `0x6A1` | Read-only health on the physical interface. Switching is simulated only. |
| Discovery | `0x700` | `0x701`, `0x702`, `0x704` | EPS, radio or payload respectively. Probe one peer at a time on an idle bus. |
| Radio, node 2 | `0x710` | `0x711` | Identity and receive-only health. |
| Payload, node 4 | `0x740` | `0x741` | Identity and status while powered and ready. |

The primary staggers health polls at 1 Hz per identified peer. See
[D03 timing](electrical.md#d03-can-a-topology-and-timing) and
[D12 traffic](electrical.md#d12-can-traffic-and-communications-capacity).

## Power distribution

| H2 pads | Source and path | Load |
|---|---|---|
| 25, 26 | EPS regulated 5 V | Radio and IHU. JP3 feeds A and JP4 feeds B. Each IHU node has its own 3.3 V regulator. |
| 27, 28 | EPS regulated 3.3 V passes through the IHU | Radio only. Keep the two IHU regulator outputs separate from this rail. |
| 29–32 | Four stack GND contacts | All boards. Keep the battery sense return on its own side of EPS shunt R44. |
| 45, 46 | One switched, unregulated feed from EPS Q10 and U15, observable at TP11 | Carrier input `MAIN_STACK_IN_POS` feeds local 5 V and 3.3 V converters. The radio joins these two pads without drawing power from them. |

The provisional [D02 steady allocations](electrical.md#d02-regulated-rail-allocations)
are 100 mA for both IHU nodes together and 400 mA for the radio at 5 V.
At 3.3 V the EPS reserves 350 mA locally and allocates 150 mA to the radio. Inrush and peak limits remain open. The switched
payload feed has a [separate budget](electrical.md#d05-switched-payload-contacts).

### Which cable and which terminator?

Use exactly two 120 Ω ends on the stack. [Factory assembly excluded Y24 JP1](../../hardware/comms/releases/review_20261004_1100/evidence/assembly-exclusions.json).
With the radio isolated and unpowered, verify the fitted header and link.
Close JP1 and check for about 120 Ω through R5 across CAN A. If the link is
unavailable, leave JP1 open and use one external 120 Ω terminator at the
radio end. Leave IHU JP1 open and EPS R13 unpopulated. Count any analyzer
termination and keep a short passive tap unterminated.

| Configuration | EPS to carrier | Second 120 Ω end |
|---|---|---|
| [Three boards](stack/three-board.svg) | No lower extension | Removable plug across EPS H1.1 and H1.3 |
| [Four-board design](stack/four-board.svg) | Eight independent conductors. H1.1/3, H2.29–32 and H2.45/46. No splice in the cable. | Carrier R53 replaces the plug |
| [Independent carrier supply, BQ-06](stack/isolated.svg) | Six conductors. H1.1/3 and H2.29–32 only. **Omit and insulate both H2.45 and H2.46.** | Carrier R53 replaces the plug |

The [Fit 6 assembly plan](../../hardware/payload_compute/review/ground-prototype/README.md#assembly-review) leaves R53 unpopulated.
With power removed and rails discharged, verify continuity to U22, then fit
and verify R53 before extending the trunk. Keep R53 in place while the
carrier is connected, even with its power off. Expect about 120 Ω at each
isolated end and 60 Ω across the assembled pair. Recheck after every
change. Test each cable wire with both ends detached because board ties
can hide an open conductor. The [independent fixture](engineering-a/bench.md#bq-06--fit-6-and-simulated-shutdown)
requires separate approval and isolation evidence. Neither cable carries
CAN B or the regulated stack rails.

## External connections

Connector numbers are local to each board. Use the
[external pin assignments](electrical.md#external-connectors-and-isolation)
for mating faces, polarity and isolation checks.

| Board | Connection | Purpose |
|---|---|---|
| Radio | J9 | Shared UHF port. The receive test uses a terminated, instrumented fixture with no antenna. |
| IHU | J12 for A and J13 for B | Service probes. Cable mapping and supply direction remain open under SVC-02. |
| EPS | J4, J2 and J1 | Pack power, pack sensing and separate charger temperature sensor. J2 also carries raw battery potential. |
| EPS | J7–J10 and SW1/SW2 | Solar inputs and battery/solar inhibits. [Rev E](../../hardware/pv_panel/README.md) on +Y provides the remove-before-flight opening and connects to J9. Rev E.1 serves +X, −X and −Y on J7, J8 and J10. |
| Carrier | J3, J2 and J1 | Orin Nano 8 GB, fan and empty Wi-Fi socket. Ground target is a cooled P3767-0005 with the non-Super 7 W profile verified. |
| Carrier | J4, J5 and J6 | Three IMX296 cameras. Provisional filters are 770, 750 and 780 nm respectively. Verify each ribbon and stream. |

## Startup and shutdown

### Isolated commissioning

Start with unpowered BQ-01. Keep the real EPS, radio and carrier disconnected.
Before attaching A, qualify the [CAN Feather simulator](../../firmware/eps/bench_peer/README.md)
under the [BQ-02 reset checks](engineering-a/bench.md#fixture-reset-checks).
The [primary run](engineering-a/bench.md#primary-run) uses A alone on JP3
with the Feather as its only active peer. Use only `status` and `probe eps`
on A. Expect an ACK without a service reply in
`ACK_ONLY`. Follow the run card to rearm in `EPS_READ_ONLY` and probe again
for simulated health. Qualify B separately in BQ-03 before fitting both feeds.

### Stack design and operator actions

The [bench procedure](engineering-a/bench.md) controls each stage. BQ-05
awaits native EPS firmware and Rev B release. BQ-06 requires carrier release
and a separately approved independent supply.

1. **Start locally.** [EPS starts its essential rails](electrical.md#startup-and-shutdown-responsibilities)
   without a CAN request. PB15 stays low through reset. EPS must enable its
   CAN A branch locally with TX recessive before it can answer. Y24 boots muted.
2. **Check authority.** Both IHU nodes start silent and check their UIDs.
   By default A is primary and B listens only. B never takes over on timeout.
   [Reassignment](electrical.md#d04-dual-ihu-command-authority) requires
   isolation and manual reprovisioning. The primary enters SAFE with
   **no peers selected**.
3. **Select peers from the primary console.** Issue [one probe at a time](../../firmware/ihu/engineering_a/README.md#can-a-schedule-and-bench-operation)
   on an idle bus, at least 2 s apart. Use `probe eps` for read-only health.
   With J9 terminated and no antenna, `probe radio` starts a receive session.
   After discovery the primary runs HELLO and checks firmware identity
   before polling. The [first radio health exchange](../../firmware/transceiver/engineering_a.md)
   reports muted. The radio enables receive only after a successful reply,
   an authority match and local checks. RF TX stays inhibited.
4. **Admit the payload.** After verifying independent power and readiness
   on the approved BQ-06 fixture, enter `payload ready`. This records local
   readiness without switching power. Issue `probe payload` and wait for
   fresh status confirming STOP capability.
5. **Exercise simulated shutdown.** Issue `payload stop` once. The
   [Jetson](../../firmware/payload/engineering_a.md) accepts STOP, finishes
   writes and reports data saved. Poweroff is simulated by default. Hardware
   shutdown remains **unconfirmed**. Neither the reply, silence nor a timeout
   authorizes a cut. See [D07](electrical.md#d07-payload-shutdown-and-recovery)
   for the delay and restart checks that still need qualification.

## Ownership and evidence

| Proposed lead | Interface | Next evidence |
|---|---|---|
| Austin Burris | Stack, IHU authority, shutdown and D13 coordination | Independent interconnect check, probe wiring, silent monitor and recovery traces |
| William Ball | Power, EPS services, source harnesses and inhibits | Rev B release, native read-only peer, rail and isolation measurements |
| Nick Grabbs | Y24 and RF startup | Fitted termination, design parity and measured mute through reset |
| Jacob Timmons | Carrier and payload | Fit 6 release, 5 V margin, fit, cooling and camera verification |
| Dustin Johnson | CAN traffic and communications capacity | Synchronized timing, bus load and loss evidence |

[D13](electrical.md#proposed-ownership) identifies the affected reviewers.
Names are proposed assignments. The [verification matrix](engineering-a/matrix.md)
maps each decision to tests. Record the exact build, assembly, results and
independent review in the [manifest](engineering-a/manifest.md) and
[report](engineering-a/report.md). Simulation alone cannot close a hardware gate.

## Updating the diagrams

Edit the [full](stack/four-board.svg), [three-board](stack/three-board.svg),
[isolated](stack/isolated.svg) and [pinout](stack/pinout.svg) SVGs as applicable.
Keep the source revision, drawing labels and embedded links together. The
pinout uses the [public stack preview](../../hardware/mechanical/assembly/public-Stack.png).
From the repo root, use Python 3.10+, `pypdf`, `rsvg-convert` and Arial.
The mobile test uses Node.js with Playwright and Chromium. Set `CHROME`
to use a local browser executable.

```sh
python3 docs/interfaces/stack/export.py
python3 docs/interfaces/stack/test_stack.py -v
node --test docs/interfaces/stack/test_viewer.cjs
```

Review all four HTML views and both PDF pages before committing the
updated sources and exports.
