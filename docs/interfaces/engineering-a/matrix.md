# Engineering A verification matrix

[Plan](README.md) · [Electrical ICD](../electrical.md) · [Bench gates](bench.md) · [Report](report.md)

Use the D-number to locate the controlling ICD decision. Every physical row
starts open. Copy one row per test into the run record, attach evidence,
and record the actual outcome and independent review separately.

| Decision | Offline support | Hardware evidence or remaining review |
|---|---|---|
| D01 stack | Configuration manifest | BQ-01 and BQ-06, fitted order, mating map, adapter length and returns |
| D02 rails | No physical inference | BQ-02–05, startup, ripple, load limits, current and temperature waveforms |
| D03 CAN A | INT-02/03/08/10 | BQ-01/04/07, two ends, polarity, clock error, sample point and wire timings |
| D04 authority | INT-01/06/11/12, provisioning and flash tests | BQ-02/03, paired readbacks, TXD traces, isolated monitor ACK test |
| D05 switched contacts | INT-04 models the shared command only | BQ-01/06, continuity per leg. Sharing, inrush and reverse feed require separate power qualification |
| D06 carrier | INT-05 exercises the responder | BQ-06 after Fit 6 assembly and fabrication review, separate converter and fit records |
| D07 shutdown | INT-04/05/09 plus [Jetson regressions](../../../firmware/ihu/tests/test_payload_d07.py) | BQ-06/07, timed A4/A5/A6, durability and missing-final handling. Physical halt and cut delay open |
| D08 EPS | INT-02/04/07/09 and [guard tests](../../../firmware/ihu/tests/test_eps_power.py) | BQ-05, native read-only endpoint, sensor calibration, PB15 low and TP11 measurement |
| D09 radio | INT-02/08 and Y24 tests | BQ-04/07, muted startup, receive-only recovery, measured J9 silence |
| D10 sources | INT-07 exercises reported data only | BQ-01/05, approved simulated source. Battery, panel blocking, RBF operation and flight inhibits remain separate |
| D11 assembly | INT-05 uses a synthetic workload | BQ-06, physical module, verified 7 W, cooling, rail and workload evidence. Camera qualification open |
| D12 traffic | INT-02–13 and [trace tests](../../../firmware/ihu/tests/test_qualification_trace.py) | BQ-07, synchronized timings, occupancy, loss, stack margins and recovery |
| D13 sign-off | Manifest, hashes and retained logs | Endpoint agreement and second-person review. No approval from a script |

## Integrated scenarios

The [executable cases](../../../firmware/ihu/tests/test_qualification.py)
share the plan’s configuration. Unless specified otherwise, start with
both records, empty synthetic journals and an idle CAN A bus. Use the
[negative controls](faults.md) to interpret deliberate faults.

| ID | Stimulus | Required result |
|---|---|---|
| INT-01 | Boot without selecting peers | A SAFE, B cannot probe, no frames or RX lease |
| INT-02 | Probe EPS, radio, then ready payload | Three fresh sessions, matching primary observed by monitor |
| INT-03 | Run staggered polls for ten seconds | 0/250/500 ms phases, no arbitration loss, rolling peaks within targets |
| INT-04 | Simulated ON, supervised readiness, STOP, drain, explicit OFF | Reject early OFF, two modeled state changes, explicit recovery |
| INT-05 | Overlap STOP, EPS reply and pending capture write. Also interrupt a partial status poll | STOP wins, A5 before drain, healthy EPS/radio, synchronized file before A6. Identify interrupted polls separately |
| INT-06 | Remove A across inventory aging, restart A | No B takeover, radio lease expires, new A boot needs fresh sessions |
| INT-07 | Invalid gauge, later fresh input, EPS reply loss | Refuse initial ON, no automatic cut, radio still fresh |
| INT-08 | Collide STOP and Y24, recover, reset radio | STOP wins, RX lease lost, fresh discovery restores it, reset retires session |
| INT-09 | Lose A6 after local echo or change EPS bus-off count | Unknown or revoked authority, no modeled OFF |
| INT-10 | Saturate routine load then overflow each ring independently | STOP admitted despite load, lost frame counted, pending outcome unknown, inhibit |
| INT-11 | Inhibit on bus-off, restart primary, probe EPS | Silent until reset, fresh EPS only, no replay |
| INT-12 | Reassign B with A isolated, preserve journals. Separately inject retired A service requests and a stale discovery frame on CAN A | B alone commands. EPS stays with B. Radio loses RX and Jetson stops on conflicting discovery. Require explicit restart, fresh sessions and no replay |
| INT-13 | Compare stepped and accelerated clocks, then run endurance | Identical short-run summaries and exact full-run counts per plan |
