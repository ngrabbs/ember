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
Fit JP3 alone with power removed. Verify B has no alternate feed. Use
the [dedicated CAN Feather simulator](../../../firmware/eps/bench_peer/README.md)
and its wiring and command tables after fixture approval. Keep the real
EPS, Y24 and carrier disconnected. Do not run legacy Feather commands.
The Python model alone cannot acknowledge electrical frames.

### Fixture reset checks

Before attaching A, qualify SAFE, ACK_ONLY and EPS_READ_ONLY with an
independent approved CAN source and a passive analyzer on the isolated
fixture. Verify end termination, clock and actual sample configuration.
Record GP16, GP18, both supply rails, CAN A and the USB console together.
Use isolated, bounded single-shot probes without automatic retries.
Check the ACK slot independently of any application response.

The [LC3103 single-shot source](../../../firmware/ihu/lc3103_probe/README.md)
is a candidate for this isolated stage. Verify B1 wiring, STM B isolation,
the separately commissioned source boot page and the source's two-second
startup guard. Record the changed source boot ID and refusal of the prior
command after cold and watchdog resets. Require SAFE and `idle_fault=00`
with recessive TXD before each shot. Use `pulse`
on 0x310 for reset checks. Require no ACK from the Feather during reset
or SAFE and a measured ACK in both active modes. Use one `discover` on
0x700 per separate armed case. Expect ACK alone in ACK_ONLY and a matching
0x701 with the current Feather boot in EPS_READ_ONLY. Save source TXD to
distinguish its own missing-ACK error flag from activity by the Feather.
Require a clean TX boundary before the reply. Preserve first, TX and final
register samples. Reject mixed error counters, ambiguous ordering or any
lockout. Verify the [NO_ACK signature](../../../firmware/ihu/lc3103_probe/README.md#interpret-the-evidence)
and physical ACK slot independently.

| Case | Evidence required before attaching A |
|---|---|
| Cold power-up | Start the capture before either rail rises. Require no ACK, dominant error flags or unsolicited frames through startup and SAFE. Verify STBY high and RESET low after firmware starts. |
| Watchdog reset | From each active mode, use a reviewed watchdog test setup. Keep the MCP powered. Capture loss of CPU control through restart, the watchdog indication, new boot and SAFE. Record any instrumented image separately. |
| Processor-only reset | From each active mode, reset just the RP2040 while the MCP remains powered. Capture the entire reset interval, including before firmware runs. Check whether the old controller continues to ACK. |
| USB loss and restart | Verify loss of DTR disarms the powered fixture. Confirm reconnection cannot reuse an arm code, resume pending frames or restore a session. |

For both reset cases require silence from reset through a new explicit arm,
including no ACK or error flags. A new boot requires fresh discovery,
HELLO and identity. Board pulls can leave the MCP active while the CPU is
in reset. If silence is absent or unverified, keep the fixture off A and
review an independent hardware inhibit. A software status line cannot
close this check. Do not inject reset faults on the stack.

### Primary run

Power down and remove the independent source. Restart the isolated Feather
to clear synthetic discovery history. Verify a fresh boot and SAFE.
Restore the two-end termination with power removed.
Repeat the unpowered checks after any wiring change. The Feather is the
only other active controller during BQ-02. Keep the analyzer passive.

Capture A TXD at J8.7, CAN A, isolated UART (115200 8N1), Feather USB
and supply traces from before cold reset. Use only `status` and
`probe eps` on A. Allow at least 2 s between probes. Confirm discovery
in the 750–799 ms slot with an idle bus. Use a separate run for each
fault case. Preserve both journals and the first fault record. Stop the
IHU traffic under the reviewed shutdown procedure before disarming the
only ACK peer. Never remove a powered cable to inject a fault.

| Step | Action and required evidence |
|---|---|
| BQ-02.1 | Start A with the fixture in ACK_ONLY. Confirm matched UID, revision, nonzero boot, SAFE, recessive TXD before authorization, no unsolicited probe or other traffic. |
| BQ-02.2 | Issue one `probe eps`. Verify the ACK bit on 700 and successful A TX, with no 701 or service reply. Record the expected inventory timeout. Check that A has no EPS session. |
| BQ-02.3 | With A idle, return the Feather to SAFE and arm EPS_READ_ONLY. Reprobe. Confirm node 1, echoed nonce and nonzero fixture boot in 701. |
| BQ-02.4 | Check 6A0/6A1 HELLO and 32-byte firmware identity in successive slots. Compare the build, origin, request and both boots against the recorded configuration. |
| BQ-02.5 | Require 1 Hz A0/A1, 7 + 30 frames, correct 96-byte synthetic body, independent U7/U6 counters, PB15 low, no A2/A3. Check pacing and release through validated completion under 250 ms with [time-correlated evidence](trace.md). If unavailable leave that bound open. |
| BQ-02.6 | Fresh run. Set `omit-hello` before the first probe. Keep CAN ACK active. Verify one missing HELLO reply, timeout, no autonomous retry and no health until explicit reprobe, HELLO and identity. Verify a new valid report. Separately simulate a sent HELLO reply lost at A and repeat across the old session expiry. |
| BQ-02.7 | Exercise changed boot in simulation first. Physical reset during polling can remove the only ACK source. Defer that case until an approved reset and ACK continuity method exists. Verify loss of freshness, no reuse of old data, new discovery, identity and fresh health. If A latches silent follow D04 recovery. |
| BQ-02.8 | Fresh fault-free run. Start with 600 consecutive polls, then repeat for 3,600 (provisional). Require no errors, unexpected messages, omissions, overruns or late replies. Save UART, USB, TXD, CAN and supply evidence and counter deltas. |

Record intentional timeouts separately. In simulation suppress two
consecutive health requests and verify the third scheduled poll completes
without rediscovery. Exercise error flags, stuck pins and late TX in the
register model. Retain the first fault snapshot before resetting counters.
Apply the
[D08 recovery rules](../../../firmware/ihu/engineering_a/eps_health.md#exercise-the-integration)
for a repeated boot with prior history. No simulated value or result
qualifies the native EPS or authorizes switching or RF.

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
