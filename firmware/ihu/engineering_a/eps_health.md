# D08 · EPS Rev B read-only bench profile

This is a **proposed CAN A layout for simulator testing** against
[D08 and D12](../../../docs/interfaces/electrical.md#d08-eps-health-and-commands).
Review the offsets, flags, units, error codes and vectors with the EPS and
ground owners before freezing them. The [ground dictionary](../../../ground/ember/dictionary.json)
records `can_services.EPS_REV_B_HEALTH` separately from native messages.
There is no RF ID or change to the Feather `POWER_STATUS` record.

## Exercise the integration

From the repository root, run the [offline responder](../../eps/bench.py)
and tests. The example prints synthetic frames with millisecond timestamps
and does no device I/O. The [linked ARM test](../tests/engineering_a_arm.py)
feeds the real STM32 transmit elements to the responder and returns its
replies through simulated FDCAN registers. See [build instructions](README.md#build-and-check).

```sh
python3 -m firmware.eps.bench
python3 -m unittest discover -s firmware/ihu/tests -v
```

For a future instrumented bench, follow the [D04 startup checks](README.md#observe-startup-and-qualify-on-hardware)
with loads and RF inhibited. Only the provisioned primary may issue
`probe eps`. Node 1 uses the D12 idle slot on 700/701 hex. Verify the
nonce and nonzero boot. Send one transaction per EPS slot on 6A0/6A1 hex.

| Phase | Types in hex | Body bytes | Required evidence |
| --- | --- | --- | --- |
| HELLO | 01 / 02 | 0 / 0 | Current boot, origin and full request match |
| Firmware identity | 18 / 19 | 0 / 32 | [Existing identity](../../comms_transport/firmware_info_wire.h), dirty flag 0 or 1, embedded boot equals sender |
| Health at 1 Hz | A0 / A1 | 4 / 96 | Expected EPS boot in request, 7 + 30 frames, advancing report sequence and valid layout within 250 ms |

Expect identity and first health in successive slots after HELLO. Identity
correlates builds without authenticating them. A failed HELLO or identity
exchange requires a new operator probe. A missed HELLO acknowledgement
suspends EPS traffic until that probe succeeds. A change of EPS boot
clears all samples. After suspension, use `probe eps` and repeat HELLO
and identification.
If the same boot had a previous report, the first matched health reply
sets a new baseline for all three counters. Keep the prior raw sample
and timestamp as history with `fresh=0`. Only a subsequent advancing
controller report restores live transport. Each sensor must independently
advance and pass its checks before its readings can be valid. Allow for
the slower U6 conversion. This recovers after gaps of 32768 updates or
more. Ordinary discovery during a healthy session never resets counters.

The offline peer times the entire exchange from the first request
fragment. It schedules a reply only if the last frame falls strictly
before 250 ms. It drops requests during a reply, including duplicates,
and reserves 2 ms between frames. An exact duplicate after the route
is free returns the cached bytes. A late or overlapping request cannot
change identity, the report counter or the cached reply.

## Proposed response layout

Use v1 transport, big-endian byte order, unsigned fields unless marked signed.
The sender boot lives in the envelope. The following offsets start at body byte 0.

| Bytes | Contents in order |
| --- | --- |
| 0–1 | Layout 1, board revision 2 |
| 2 | CAN state bits 0–1 (active, warning, passive, bus-off), controller quality in bits 2–4, upper bits zero |
| 3 | From bit 0, PC15, PA8, PD0, PB15 commanded high, PD3 released, U6 PEC passed, U7 commissioned, U7 awake |
| 4–7 | Last command result raw byte, TEC, REC, U7 discharge allowed (0 or 1) |
| 8–15 | Uptime in ms and raw reset flags, each 32 bits |
| 16–21 | Bus-off count, controller sequence, controller age in ms, each 16 bits |
| 22–23 | U7 quality, U6 quality |
| 24–29, 56–61 | U7 and U6 respectively. Each has 16-bit sample sequence, measurement age and read age in ms |
| 30–41 | U7 pack, group 1 and group 2 mV, signed net mA, signed TS1 and TS2 in tenths of °C, all 16 bits |
| 42–55 | Battery status (16), safety, permanent fault and operation status (32 each) |
| 62–95 | U6 raw 16-bit [register words](../../shared/ltc4162_registers.h) in address order, hex 14, 29, 34–40 inclusive, 43 and 4A. Omit BSR and JEITA region |

Qualities are 0 unavailable, 1 valid, 2 unqualified, 3 stale and 4 read
error. An unknown age is 65535 on the wire and 4294967295 locally.
The EPS reports measurement age from the oldest required sample. If it
cannot bound the actual conversion time, mark it unqualified. A register
read can update read age without advancing sample sequence. Increment
each counter on new evidence, including the first valid measurement
after unavailable data. Sequence advances of 1–32767 are forward modulo
65536. A repeated or older controller report cannot refresh the exchange.

For a given valid U7 sequence, byte 7 and bytes 30–55 are fixed. For a
given valid U6 conversion, bytes 78–91 are fixed. A contradictory repeat
disqualifies that source until a newer valid sample arrives. The original
values are historical. The UART counts conflicting reports per source
and shows the latest disputed U7 status words separately. Treat those
words as evidence to investigate. A failed read cannot establish a new
measurement by returning placeholder bytes.

U6 status and configuration (62–77 and 92–95) may change between ADC
conversions. Show them with the current read age only after a successful
PEC check and a bounded read time. Suppress the status line for an older
conversion, failed read or expired read age. An older conversion cannot
replace the saved ADC values, status words, PEC result or read time.

## Interpret the UART snapshot

Use `status` or observe the approximately 1 Hz snapshots after discovery.
`live=1` means a current exchange. Check each source separately. A failed
poll immediately suppresses live output and calibrated conversions. The last successful exchange
expires at 3000 ms from validation. For each measurement, add the whole
request-to-validation interval as a conservative transit bound, then local
elapsed time. Expire controller and pack at 3000 ms and charger at 6500 ms.
Rereads cannot reduce the original age or restore a degraded sample.
A failed sensor leaves the other sources independently observable.

- PC15, PA8 and PD0 are active low. Treat PB15 and PD3 as commanded
  states. Payload power, trip, contact currents, regulated rails, RBF,
  panel measurements, halt and qualified state of charge are unavailable.
- U7 requires PD3 released, PD0 high and a commissioned, awake gauge.
  Holding PD3 low disqualifies U7 even if PD0 remains high. After release,
  the EPS must check the interface and gauge again and take a fresh sample
  before reporting valid with a new sequence. A reread of the disabled
  interval cannot restore validity. Net current is positive charging.
  Status words remain raw. Discharge permission is a gauge observation.
- U6 requires successful PEC, L40 chemistry, two detected groups and an
  active valid ADC for conversion. Current is displayed in µA and die
  temperature in milli-°C. Each 33 mΩ shunt gives ±44,424 µA at ±1000 counts.
  Positive IIN enters the system and positive IBAT flows toward the battery.
  Neither replaces U7 current. Verify [the fixed vector](../tests/test_eps_rev_b.py)
  against both endpoint implementations before connecting real sensors.

The STM32 and the original read-only responder keep ON and OFF inhibited.
The [separate host simulation](eps_power.md) exercises guarded commands.
UART reports the first sensor hold against the external-input fixture.
No sample or session permits physical switching, fault clearance or RF.
Actual EPS firmware, source calibration, PB15 reset behavior, PB9 and CAN
branch startup, electrical limits and on-wire timing remain bench work.
