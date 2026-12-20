# Fault injection and recovery matrix

[Scenario index](matrix.md) · [Bench procedure](bench.md)

Start from a new isolated host fixture for each case. All injections below
are offline. A physical repeat needs separate review and an approved
fixture. Never bridge a fault generator or the guarded EPS simulator onto
the hardware bus. Use the named tests and save their log with the run ID.

| Case | Injection and timing | Expected indication and recovery | Regression |
|---|---|---|---|
| F01 | Remove A after healthy polling, wait past inventory expiry | B never probes. RX lease expires. Reboot A, compare boot IDs, require fresh sessions | INT-06 |
| F02 | Supersede primary between switch fragments or during reply | Discard stale authority and STOP evidence. Retain commanded state. Require read-only discovery | [Guard tests](../../../firmware/ihu/tests/test_eps_power.py) |
| F03 | Drop HELLO ACK, then send an invalid HELLO | No blind retries or identity progress from a rejected HELLO. Explicit new discovery after loss | Guard tests, read-only scheduler |
| F04 | Fail gauge read, regress or change a repeated sample, swap source during A2 | Block new ON. Require advancing measurements, source agreement and new release. No automatic OFF | INT-07, guard tests |
| F05 | Overlap A4 with EPS health reply and blocked file write | STOP wins arbitration. A5 before storage completes. A6 only after checked synchronization | INT-05 |
| F06 | Align A4 with Y24 response, then reset radio | Single-shot loss retires receive session. Finish STOP, revoke readiness, recover, probe again | INT-08 |
| F07 | Lose A6 at IHU after local echo, or increment EPS bus-off count after A6 | No normal cut. Operator investigation and new evidence required. No automatic restart | INT-09 |
| F08 | Reject or fail a checked write, lose final echo | Withhold successful completion or record local failure. No automatic repeat | [Jetson tests](../../../firmware/ihu/tests/test_payload_d07.py) |
| F09 | Burst routine traffic, then exceed 48 shared or 16 STOP entries | Count overload, admit STOP ahead of background traffic, latch silent on overflow, record unknown | INT-10 |
| F10 | Inject bus-off at IHU after polling | No traffic until reset. Reconcile each peer separately. No command replay | INT-11 |
| F11 | After isolated reassignment inject former A service requests, then test an old A discovery on the shared bus in a separate run | Reject the former boot. Check EPS ownership, RX loss and Jetson exit. After three failed polls require explicit probes, new Jetson boot and fresh status. Physical isolation remains a BQ-03 check | INT-12 |
| F12 | Damage, duplicate or reorder recorded packets, remove A5 or A6, skew clocks | Analyzer reports specific findings or unverified timing. Never infer halt | [Trace regressions](../../../firmware/ihu/tests/test_qualification_trace.py) |

Record the exact injected event, expected and actual counters, session IDs,
time to detection, operator action and time to recovery. A detected fault
passes only its negative test. Its losses cannot be counted as nominal
qualification data. Preserve unexpected behavior and repeat after correction.
