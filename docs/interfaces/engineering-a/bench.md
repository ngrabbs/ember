# Attended bench procedure

[Plan](README.md) · [ICD](../electrical.md) · [Run record](report.md)

**Planning only. No hardware release.** Record stages in order. Proceed only
with the approved assembly, independent test supervision and the required
prior evidence. If a board or approval is missing, use the offline model
and mark that physical stage blocked. Keep the default simulated STOP
configuration. No physical switch command, live poweroff, CAN B traffic,
RF transmit test, live camera command, battery or solar operation is in scope.

Before each run, fill out the [configuration record](manifest.md), assign
an operator and observer and establish a reviewed isolation and abort
procedure for the fixture. Use current-limited supplies, appropriate voltage
and current probes, a scope, a CAN analyzer with selectable termination
and listen-only mode, isolated UART acquisition and synchronized capture.
Radio work additionally needs an approved terminated J9 fixture and RF
instrumentation. Record calibration and timing uncertainty. Secure raw
logs and provisioning records outside Git.

Stop on unexplained heating, current or rail excursions, backfeed, unexpected
dominant drive, RF output, loss of mute confirmation or any unexpected
command. Follow the fixture abort procedure, preserve the first fault and
investigate before restarting. Keep protection independent. A timeout
never authorizes a power cut. After interruption apply [D07 recovery](../electrical.md#exceptions-and-restart).

## BQ-01 · Unpowered configuration

1. Verify disconnected sources and discharge, including alternate USB,
   SWD and UART feeds. Check orientation, stack contacts and shorts against
   [D01](../electrical.md#d01-stack-configuration-and-interconnect).
   Identify H1.1 low and H1.3 high. With the normal eight-conductor adapter
   detached at both ends, check each CAN wire, each of H2.29–32 and each
   of H2.45/46 separately. Check isolation from all other positions and
   hardware. Board ties can hide an open conductor. Label and set aside
   this adapter during independently supplied carrier tests.
2. Keep IHU JP1/JP2 and radio JP2 open. Leave EPS R13 unpopulated. For
   a simulator fixture count its end resistors. For the three-board trunk
   check radio JP1/R5 and the removable EPS plug. Confirm approximately
   120 Ω at each isolated end and 60 Ω across the assembled, unpowered
   pair. Count the analyzer termination. A short tap stays unterminated.
3. Record measured values, polarization, stub lengths, feed isolation,
   fitted links and photographs. Require the applicable fit, source,
   harness and SVC-02 supply-direction approvals before energization.
   Include source, analyzer, scope, USB, debug and fixture return paths
   in the approved instrument diagram. On Rev B, J4.1 and J2.1/5/7 are
   `GND_BMS_RAW`. Verify that no instrument or simulated source bypasses
   the 2 mΩ R44 path to stack GND. Check J2.3 as an alternate raw positive
   feed even with J4 disconnected. Follow [D10](../electrical.md#battery-power-and-sensing).

## BQ-02 · Primary alone

Follow [paired provisioning](../../../firmware/ihu/engineering_a/README.md#provision-a-pair-offline)
with one application and separate assignments. Preserve both journals.
Fit JP3 alone with power removed. Verify B has no alternate feed. Start
with an approved active acknowledging CAN peer, a passive analyzer and
an isolated simulator fixture. Capture cold reset through initial status.

Expect a nonzero boot, matching revision and UID, SAFE, no unsolicited
probes and recessive TX before authorization. Record A TXD at J8.7 and
CAN A together. Use `status` at 115200 8N1. With a qualified external
read-only peer exercise `probe eps`, identity, then health and lost HELLO
recovery. The Python EPS fixture operates in memory only. It cannot act
as an electrical ACK source. Do not run legacy Feather commands.

## BQ-03 · Monitor and dual IHU

With the fixture isolated, qualify B off-stack on JP4 alone. Record J4.7,
CAN A and B UART across startup, resets and loss of A. With all other ACK
sources disabled and the analyzer passive, use the approved single-shot
source. Require no B acknowledgement, frames or dominant error flags.
Check attempted monitor console commands remain local. Restore the active
peer for normal exchanges. After B passes, isolate and discharge before
fitting both feeds. Repeat resets, compare J8.7 and J4.7 and verify only A
commands. Record JP3 and JP4 currents separately and sum them against the
100 mA steady allowance at 5 V. A manual role
transfer is a separate isolated service test under D04 with new records
and matching endpoint builds. No timeout changes roles.

## BQ-04 · Y24 receive only

After Y24 parity, population and rail checks, use the original Pico with
the [dedicated receive image](../../../firmware/transceiver/engineering_a.md)
matching the actual D04 primary and revision. Keep J9 terminated and
instrumented, with no antenna. Observe both supplies, GP10, GP16, clock
outputs, CAN A and J9 during cold start, reset, `probe radio`, health,
expected receive input and loss of authority. Both local CAN chips must
pass self-checks. GP3 stays high. Require muted boot, first health muted,
then CLK1 only, no beacon, reply or measured TX. Record bandwidth and
measurement floor. Treat `mute_unverified` as a stop condition.

Capture both supply ramp orders, stack 5 V, delayed local 5 V after U15,
stack 3.3 V, the switch supply and GP11. Check GP11 low at boot and high
only after successful receive enable. Measure the Y24 steady loads against
400 mA at 5 V and 150 mA at 3.3 V, including RF bias with drive muted.

Compare control CNF `00 F0 86` and trial `40 AE 81` on unchanged wiring
and traffic at 500 kbit/s. Record actual clocks and receiver errors, edge
settling, arbitration and decode gaps. Keep the 87.5% profile provisional.

## BQ-05 · Three-board stack, EPS read-only

**Blocked pending Rev B release and native read-only firmware.** With
approved simulated sources, qualify regulated rails and dummy loads
separately before connecting the stack. No live payload. Verify RBF
configuration, PB15 low through reset, TP11 directly, PB9, CAN branch
startup, controller and isolated gauge status against local instruments.
U15 provides no independent output readback. Require separate U7/U6
sequence and age checks, stale at 3 s and 6.5 s respectively, and immediate
invalidation of failed polls. Re-probe after failed HELLO.

Capture PB9 low, recessive TX, `3V3_CANA`, U13 fault at TP9, the provisional
20 ms wait and first valid discovery on a common timeline. TP9 requires
an external instrument. Verify both U8 supplies before polling the isolated
bus. Run the [D08 sensor and freshness cases](../electrical.md#evidence-to-close-d08)
with the approved simulator. Defer switch-command testing. Check the
350 mA local 3.3 V allocation including CAN and monitor power. Only the
radio's 150 mA allocation crosses H2.27/28.

Measure [D02](../electrical.md#voltage-and-ripple-acceptance) simultaneously
at EPS and receiving ends with local returns. Record startup separately.
Apply these provisional steady EPS and post-start load windows.

| Rail | EPS | Load including steps | EPS ripple at 20 MHz |
|---|---|---|---|
| 5 V | 4.85–5.15 V | 4.75–5.25 V | ≤100 mV peak-to-peak |
| 3.3 V | 3.20–3.40 V | 3.135–3.465 V | ≤66 mV peak-to-peak |

Measure both IHU regulator inputs, the radio input and its 5 V rail after
U15. Record per-feed current, inrush, backfeed and temperatures. Do not infer
peak approval from the 500 mA steady allocations on each rail.

## BQ-06 · Fit 6 and simulated shutdown

**Blocked pending carrier release, independent approved power fixture and
D01/D05/D06/D10/D11 evidence.** No connection of an alternate feed to the
switched stack net. A carrier-only fixture requires verified isolation.
Full-stack power-path acceptance remains open until separately authorized.

Use a separately reviewed, keyed CAN A and reference fixture for this
stage. Carry H1.1/3 and H2.29–32 only. Physically omit and insulate **both**
H2.45 and H2.46 across the interconnect. The radio, EPS and carrier each
join the two contacts locally. A single open leg cannot isolate the feed.
Before connecting a source, record the two breaks, four individual returns
and isolation from EPS power with the fixture detached and again assembled.
Check the grounded module mounts for unintended paths. With approved
carrier-only power, monitor PB15 and TP11 for any backfeed throughout the
ramp and shutdown. Abort on any unexpected voltage. Keep the EPS switch
inhibited. This setup cannot qualify D05 sharing or a physical cut.

Check the [Fit 6 population](../../../hardware/payload_compute/review/ground-prototype/README.md#assembly-review),
including J2, ground-only R40 and normally unpopulated R53. With sources
removed and discharged, verify U22 continuity, fit and verify 120 Ω at R53
and remove the EPS plug when extending the trunk. Repeat BQ-01. Leave
R53 in place with the carrier connected and off. Verify no stuck dominant
state or bus backfeed.

After separate electrical qualification use the cooled P3767-0005, external
microSD provisioning, verified non-Super 7 W mode and no Wi-Fi. Confirm
native CAN settings, echo support, storage and a single [Jetson responder](../../../firmware/payload/engineering_a.md).
Use a temporary private run tree and only local checked writes. Follow
`payload ready`, `probe payload`, fresh capable status and `payload stop`.
Record A4, A5, drain and file sync, A6, local echo and IHU validation. Keep
power supervised. Record **shutdown unconfirmed**. Retain the outcome
before `payload unready` and `payload recover`. Never infer Linux halt
from A6 or CAN silence. Separate later testing must qualify the final
timeout, A6-to-rail-decay interval plus margin, discharge and restart.

## BQ-07 · Concurrency, faults and endurance

Use the [capture guide](trace.md) and [fault matrix](faults.md). Establish
a nominal trace before any separately approved fault exercise. Keep
destructive faults and saturation in simulation. Use one discovered peer
at a time during admission, at least 2 s between probes. Then run the
three staggered 1 Hz streams, controlled workload and STOP under UART load.
Record an independent release timestamp for each measured poll and match
it to the primary's D12 sample and validation timestamp per [trace analysis](trace.md).
Check measured request release, validation, bus load, queue peaks, task
margins and losses. Require zero lost control frames and zero missed
deadlines under qualified nominal load. Investigate every threshold excursion.

Propose eight attended hours only within approved source, workload and
thermal limits. Record coverage gaps, resets, workload and time per
state. Use simulation where duty cycle or hardware remains unapproved.
An interrupted run cannot substantiate continuous duration. Archive the
configuration, report, raw traces and independent review per D13.
