# Y24 receive-only integration with the Engineering A IHU

**Ground development only. RF transmission stays inhibited.** Pair the original
RP2040 Pico on Y24 with the [Engineering A STM32 firmware](../ihu/engineering_a/README.md).
Use the dedicated `y24-engineering-a-rx.uf2`. The legacy transceiver builds include
transmit paths. In particular the older RX-only startup sends a beacon first.

## Build and check offline

Set `PICO_SDK_PATH` to the Pico SDK. Use the actual primary letter and assignment
revision from the [D04 provisioning register](../ihu/engineering_a/README.md#provision-a-pair-offline).
The example uses synthetic A, revision 1. These values select the expected IHU
boot prefix. A role transfer requires a matching build and a new session after
physical isolation and reprovisioning.

```sh
out=build/y24-engineering-a-rx
cmake -S firmware/transceiver -B "$out" -DPICO_BOARD=pico \
  -DTRANSCEIVER_ENGINEERING_A=ON -DD09_PRIMARY=A -DD09_REVISION=1 \
  $(python3 firmware/transceiver/source_identity.py --cmake-args)
cmake --build "$out" --target transceiver
shasum -a 256 "$out/y24-engineering-a-rx.uf2"
python3 firmware/transceiver/tests/check.py
python3 firmware/transceiver/tests/rx_decode_check.py
python3 -m unittest discover -s firmware/ihu/tests -v
```

Follow the [IHU build instructions](../ihu/engineering_a/README.md#build-and-check)
for the FreeRTOS kernel and linked ARM test. Use a separate build directory
with `-DD09_CAN_COMPARISON=ON` for the D03 87.5% trial. The default control
uses CNF1/2/3 `00 F0 86` and the trial uses `40 AE 81` on CAN A. Both target
500 kbit/s. Record the timing option, assignment and binary hashes alongside
the Git revision. The CAN firmware identity alone does not encode build options.

## Receive sequence

1. Before probing, confirm the [D09 hardware checks](../../docs/interfaces/electrical.md#d09-radio-implementation-and-rf-startup),
   both supplies, actual build, D04 authority, CAN timing and staged termination
   on the attended bench. Use a terminated, instrumented J9 setup. The radio has
   no qualified rail readback. An operator must check the rails externally.
2. On every reset the radio drives GP10, GP16 and GP11 low, disables all outputs
   and checks Si5351A register 3 for `FF`. It programs and checks the fixed
   435 MHz receive LO with the outputs still disabled. Both MCP25625s must
   pass independent register and internal loopback tests. GP3 stays high.
   USB prints diagnostics only. There is no saved-profile restore, beacon,
   RF queue, transmit clock routine, RF response or reverse CAN service.
3. On the authorized primary, `probe radio` starts discovery at node 2
   (`700/702` hex). Treat this as starting a receive session. The primary
   follows with HELLO, firmware identity and then health on `710/711` hex in
   successive 250 ms phase slots, one per second. The monitor stays silent.
   Check the UART identity and active settings. The radio checks the primary
   position, revision and journal slot. These checks assume an isolated bench
   and correctly provisioned boards. CAN boot identifiers cannot authenticate
   a sender or distinguish assemblies with identical assignments.
4. The first health exchange reports the muted state. Only after the final
   reply frame succeeds with a matching radio boot and current primary does
   the radio recheck the pins and lock, enable CLK1 alone, verify `FD` and
   raise the GP11 indicator. The next poll should report `Y24=receive_only`.
   GP10 and GP16 stay low. Use the UART `status` command on the IHU for a snapshot.
5. GP27 feeds 32,768-sample DMA windows at 8 kS/s. The receiver pauses sampling
   while searching each window for up to 500 ms, servicing CAN during the search.
   After trying the preferred and measured intermediate frequencies it
   searches in 250 Hz steps, then fills in the remaining 25 Hz offsets.
   The 500 ms deadline can still truncate the search. The host timing
   regression accounts for minimum SPI polling time only. Measure actual
   search coverage on the Pico with CAN traffic present.
   It counts at most one CRC-valid DBPSK v3 envelope per window and discards
   the contents. Expect gaps between windows. There is no packet dispatch,
   automatic reply, identity burst, heartbeat or downlink.

**Provisional loss rule.** A missed health poll immediately makes the IHU sample
historical. Both sides expire health at 3 s. The Pico measures from the first
fragment of the last successfully answered new query. Intermediate session
steps also expire after 3 s. A completed exact duplicate returns cached bytes
without renewing the session. A health query with a missing or mismatched
radio boot is discarded without replacing the cache or advancing the request
number. After expiry the Pico disables the outputs and
requires a fresh probe, HELLO, identity and health. A primary boot change
observed in discovery, or a conflicting sender on the service, revokes the
old session. A radio reboot requires a new probe. A silent reset at the far
end can only be detected through subsequent traffic or expiry. This timeout
does not assign any TX permission or timing.

**Recovery.** The Pico accepts one new HELLO per discovery. After a missing
or rejected HELLO acknowledgement, check the link and issue `probe radio`
again from the authorized primary. The IHU stops trying until that probe.
Losing CAN arbitration alone cancels the response, drops the session and
mutes the receiver. After a failed health exchange the IHU can take three
misses to suspend polling. Once suspended, repeat discovery and the full
handshake. No interrupted reply is retried automatically.

**Faults.** Lost lock, bad readback, GPIO mismatch, controller errors or ADC
faults latch the receive path off. A conversion error in any captured sample
invalidates the whole window. A clipped signal or missing packet alone does
not trip the receiver. Check faults locally and reset under supervision.
If a CAN abort cannot be confirmed, the Pico holds CAN A in standby.
Use local diagnostics when CAN A is unavailable.

After a fault, the Pico continues checking GP3, GP10, GP16 and the shutdown
state of register 3 and drivers 16–18. Loss of shutdown confirmation latches
`mute_unverified` while retaining the first fault code. Treat RF state as
unknown until checked. GPIO and register checks alone cannot establish RF
silence. Hardware acceptance still needs simultaneous power, GP10, clock,
J9 and CAN captures during startup, reset, reception and loss of authority.
Measure CAN latency, sampling gaps and decode performance on both timing profiles.

## Provisional health body

Use the [D12 envelope](../../docs/interfaces/electrical.md#service-packets).
The `A8` request carries the expected radio boot in four big-endian bytes.
The `A9` reply carries the sender boot in the envelope, echoes origin and full
request, and uses the following 32-byte body. Allow 7 and 14 frames respectively.
The single reply stream spaces fragments by at least 2 ms after completion.
The radio bounds the exchange to less than 250 ms from the first observed
request fragment. The IHU enforces the earlier limit from scheduled release.

| Bytes | Big-endian fields |
| --- | --- |
| 0–1 | Version 1 and Y24 board code 24 decimal |
| 2 | 0 muted, 1 receive only, 2 fault with shutdown readback, 3 mute unverified |
| 3 | Bits 0–7 indicate software TX inhibit, CAN A checked, CAN B checked, clock checked, ADC configured, GP3 high, GP10 low, GP16 low |
| 4–7 | Register 3, clock status, CAN A TEC and REC. Ignore clock data in unverified mode. |
| 8–23 | Four 32-bit counters for uptime in ms, decoded envelopes, rejected inputs and dropped frames or exchanges |
| 24–25 | RF queue depth (always zero) and CAN A EFLG |
| 26–28 | CAN A timing register readbacks CNF1, CNF2, CNF3 |
| 29 | First latched fault. 0 none, 1 mute, 2 clock, 3 CAN, 4 ADC, 5 pins |
| 30–31 | Completed capture windows, modulo 65536 |

Review the [CAN dictionary](../../ground/ember/dictionary.json) and
[fixed test vector](../ihu/tests/test_engineering_a.py) with radio and ground
owners before freezing the layout. This record has no native downlink ID.
