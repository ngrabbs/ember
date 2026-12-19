# D08 · Guarded payload power simulation

This exercise runs the [IHU scheduler](traffic.c) on a computer with an
in-memory CAN A link to a [Rev B model](../../eps/switch_sim.py) and the
[Jetson peer](../../payload/engineering_a.py). It needs Python 3 and a C11
compiler. It opens no CAN device, camera, GPIO or RF path. Run from the
repository root.

```sh
python3 -m unittest discover -s firmware/ihu/tests -p test_eps_power.py -v
```

Start with `test_observation_cycles`. This runs two complete cycles with
different simulated Jetson boots. Then inspect `test_lost_reply_requires_reconciliation`
to see how the same command can succeed at EPS and remain unknown at the IHU.
The [integration tests](../tests/test_eps_power.py) drive a millisecond
clock and the [C fixture](../tests/engineering_a_power.c) feeds the normal
scheduler and RX rings. The 500 ms test delay and deliberately narrow
windows around the synthetic health vector have **no electrical meaning**.

## Expected sequence

| Step | Evidence and behavior |
| --- | --- |
| Start read-only | Configure the model for the current D04 revision and primary. The monitor stays silent. Discover node 1, complete HELLO and identity, then require two advancing, healthy controller observations. The existing same-boot rebaseline can take an additional report. |
| Attempt ON | Supply a fresh operator ticket. Check release, source, limits and health at submission and on each fragment. Return BUSY if the EPS slot or retained result is occupied. A blocked attempt consumes its ticket. |
| Apply in the model | Recheck local inputs, source, pack, charger and clearance before changing the simulated command. Record the A3 result by request number. Wait for a new A1. Neither report measures voltage. |
| Observe | Declare the simulated Jetson ready separately, discover its boot and read its health. Start STOP while writes are outstanding. A5 closes admission. Only a matching simulated A6 after drain and sync starts the delay. |
| Attempt OFF | Wait the full interval from validation of A6, then submit a separate request. No timer issues a command. Require the same primary, EPS session, cycle, Jetson boot and STOP transaction. Log **shutdown unconfirmed** even after an applied A3. |
| Restart | Record the result, mark the payload unready and explicitly recover STOP. Recheck the low command, discharge, minimum off-time, supply, clearance and all ON gates with a new ticket. Require a new Jetson boot for the next STOP authorization. |

A release identifies the primary and EPS boots, latest health request, target,
cycle and STOP request. The operator confirms review and local clearance.
ON also requires the correct build, both RBF switches in RUN, approved source
and rails, discharged TP11 and carrier, elapsed off-time and no backfeed.
The model starts uncleared. Only its local review operation can clear a hold.
A trip or forced removal clears the command and invalidates the cycle.

Apply [D08 source ages](eps_health.md) independently. Require a good controller,
three inactive fault inputs, a commissioned awake U7 with discharge permitted,
valid pack and group voltages, signed net current and both temperatures.
With external input check U6 status, PEC, configuration, ADC and limits.
The sole ADC exception requires a confirmed battery-only mode on both sides,
current U6 communications, unavailable conversions and the ADC inactive.
The source selected for the one-use ON release must match both the last
A1 observation and the local source at the end of A2. After a source change,
obtain a fresh A1 and a new release, even if the source changed back.

The EPS model tracks U7 samples and U6 conversions independently. A repeated
sequence must retain its values and age by at least the elapsed time. A
regression, contradictory repeat or invalid sample requires a new conversion.
Forward steps of 1–32767 count as new, including wrap from 65535 to 0.
A new U6 status read cannot refresh an old ADC conversion. The simulator
accepts only its known synthetic status and configuration words. Real
register masks, calibration and source-mode evidence need review.

## Provisional wire contract

Use the [D12 envelope](../../../docs/interfaces/electrical.md#service-packets)
and [EPS_REV_B_SWITCH dictionary](../../../ground/ember/dictionary.json).
The [C codec](../../comms_transport/eps_switch.h) and Python model use layout
`0x81` exclusively for simulation. No native ground message ID is assigned.
Send eight fragments each way at 2 ms spacing on `0x6A0 / 0x6A1`. Complete
validation within 250 ms of submission. STOP takes priority. A command in
the free EPS slot displaces a coincident poll without catch-up.

| Offset | A2 request | A3 reply |
| --- | --- | --- |
| 0 | Layout 0x81 | Layout 0x81 |
| 1 | OFF 0 or ON 1 for both contacts | Applied 1 or denied 2 |
| 2 | Expected EPS boot, bytes 2–5 | Reason from dictionary, zero only for applied |
| 3 | Part of boot | Commanded state at decision |
| 4 | Part of boot | Echoed target |
| 5 | End of boot | Echoed controller sequence, bytes 5–6 |
| 6 | Latest A1 controller sequence, bytes 6–7 | End of sequence |
| 7 | End of sequence | Reserved zero |

Example ON for EPS boot 42 and sequence 2, big-endian body bytes only.

```text
A2   81 01 00 00 00 2a 00 02
A3   81 01 00 01 01 00 02 00
```

The sequence binds the request to the last report. The envelope carries
the primary origin and full request ID, with the responder boot as sender
on replies. These checks cannot authenticate a sender. The test supervisor
provides the model with a one-attempt release and simulated shutdown evidence
out of band. Neither A1 nor A2 conveys that evidence. Define and verify real
authority, local clearance and source qualification before enabling writes.

## Failure and recovery

- A newer valid boot of the configured primary retires the old session,
  partial request, clearance, releases and cached results immediately.
  Keep the commanded state. If busy, skip the discovery reply and require
  a fresh probe with a higher nonce. Only a successful HELLO permits identification.
  After a missed HELLO acknowledgement, explicitly repeat `probe eps`.
- Cache the last switch result independently of polls. An identical duplicate
  in the session returns the historical result without changing the command.
  Reject reuse with changed contents. Keep current state in A1.
- Missing, conflicting or late confirmation leaves the outcome unknown.
  Never retransmit automatically. Record the incident. If STOP is latched,
  explicitly mark unready and recover before probing. Re-establish discovery,
  HELLO, identity and advancing health before acknowledging the unknown
  outcome. A high command cannot reconstruct an old shutdown authorization.
- A lost session, authority change, failed EPS poll or invalid controller
  cancels the cycle evidence. Queued or stale replies cannot rearm it.
- Both endpoints revoke normal OFF on any change in the bus-off count
  since ON, an asserted fault input, valid denial of discharge, blocking
  U7 status or U6 alert. Check each A1, including conflicting readings,
  and recheck locally at OFF. A later healthy report cannot restore the
  cycle. An unchanged historical count and aged sensor conversions alone
  do not cancel a valid shutdown. Stale telemetry never turns power off.
  Missing A6 or a failed shutdown requires operator intervention.
  Independent protection remains local.
- `D07_FINAL_MS` bounds waiting for A6. The separate post-A6 delay defaults
  to unset. Neither interval is qualified on hardware.

## Hardware boundary

Only the host tests define `D08_POWER_SIM`. Combining it with the STM32
target or live D07 is a build error. The board sends only HELLO, identity
and health to EPS. UART `status` reports the physical inhibit and the first
sensor hold against the external-input simulation profile. Even a match
grants no permission. The original [BenchEPS](../../eps/bench.py) rejects
both switch commands. CAN B and RF transmission stay inhibited.

Keep the [D08 qualification holds](../../../docs/interfaces/electrical.md#evidence-to-close-d08).
The model does not implement native EPS firmware, physical PB15, TP11,
inrush, U15 recovery, rail decay or shutdown verification. Start physical
qualification separately with a current-limited simulator and dummy load.
