# BQ-02 CAN A peer for the RP2040 CAN Feather

**Attended simulator only. Hardware acceptance open.** Use a dedicated
[Adafruit RP2040 CAN Bus Feather](https://learn.adafruit.com/adafruit-rp2040-can-bus-feather/pinouts)
with MCP25625. The M75q can operate the USB console and record logs.
Timing and responses run on the Feather. The image has no generic CAN
sender, power controller, sensor driver, RF application or CAN B path.

Follow the [BQ-01 prerequisites and BQ-02 run card](../../../docs/interfaces/engineering-a/bench.md#bq-02--primary-alone).
A successful build gives no permission to flash, energize or connect a stack.
Keep the actual EPS, Y24, Jetson and other bus participants disconnected.
Do not repurpose a fitted IHU or Walter board. Record the spare's identity,
fitted oscillator, original image and restoration plan before changing it.

## Build and check offline

Use Arm GNU embedded GCC with newlib, CMake, Ninja, Pico SDK 2.1.1 with
TinyUSB, picotool 2.1.1, Python 3.10+ and a host C11 compiler with ASan
and UBSan. From the repo root, set `PICO_SDK_PATH` and `REVISION` to
the SDK directory and the intended D04 assignment revision (decimal).
Revision 1 is used by the synthetic tests. Use the controlled register for
physical work. BQ-02 accepts primary A only.

```sh
python3 firmware/eps/bench_peer/tests/test_peer.py -v
build=../bq02-peer-build
cmake -S firmware/eps/bench_peer -B "$build" -G Ninja \
  -DBQ02_REVISION="${REVISION:?select the assignment revision}" \
  $(python3 firmware/transceiver/source_identity.py --cmake-args)
cmake --build "$build" --target bq02_peer
picotool info -a "$build/bq02_peer.uf2"
shasum -a 256 "$build/bq02_peer.uf2"
```

Reconfigure on every code or revision change. Record the exact clean
source SHA, version, flags, board and UF2 hash. The standard
[full runner](../../../docs/interfaces/engineering-a/README.md#reproduce-the-software-checks)
includes these tests. Its BQ-02 test links the Feather application, shared
driver, simulated SPI registers and real IHU scheduler for 3,600 health
polls, two missed requests, restart, omitted HELLO and successful peer TX
with a lost HELLO reply at the IHU. The separate multi-peer soak uses the
Python EPS model. Neither run models physical ACK or propagation delay.

For isolated reset and ACK qualification, see the
[LC3103 single-shot source](../../ihu/lc3103_probe/README.md). Remove that
source and restart the Feather before attaching the primary.

## Interconnect for review

```text
  120 Ω plug                                          120 Ω Term link
  IHU A H1.1  ---------------- CAN L ---------------- Feather L
        H1.3  ---------------- CAN H ---------------- Feather H
    H2.29–32  --------------- stack GND ------------- Feather GND
                       |
                 passive analyzer
```

Use a short nominal 120 Ω twisted pair and a reference conductor.
Confirm termination on the individual ends and approximately 60 Ω across
the pair with power removed. Check the Feather's cuttable Term link before
adding any resistor. Keep IHU JP1/JP2 open. Use an unterminated listen-only
analyzer on a short tap (target ≤100 mm). Route no supply or payload feed.
The Feather is USB powered and shares the bus reference. Include USB, UART,
scope, analyzer and debug returns in the isolation review. Do not assume
USB provides galvanic isolation. See [D03](../../../docs/interfaces/electrical.md#d03-can-a-topology-and-timing).

## Operator console

Use separate terminals for Feather USB CDC (DTR asserted, one ASCII line
per command) and isolated IHU UART. Never forward a terminal between
them. On the Feather enter `status`. Require **SIMULATED EPS READ ONLY**,
the expected version, Git SHA, assignment revision, A, a new nonzero
hexadecimal boot ID and SAFE. As on Y24, the boot ID is random. Check for
reuse against the run log and stop on collision. Zero blocks arming.

| Feather input | Effect |
|---|---|
| `status` | Read mode, counters, fault and latest controller samples. In SAFE obtain the eight lowercase hex digits of a one-use arm code. |
| `ack <code>` | From SAFE enter ACK_ONLY. Controller in normal mode, no application frames. |
| `eps <code>` | From SAFE enter EPS_READ_ONLY. Same hardware ACK plus solicited node 1 replies. |
| `omit-hello` | In idle EPS_READ_ONLY before discovery, consume the next valid HELLO once without replying. Check `omit=1` before probing and the increment of `omitted` afterwards. |
| `safe` | Assert standby and controller reset, drop queued work, invalidate the code and discard the session. Use before changing modes. |

The firmware reads back GP16 (STBY) and GP18 (active-low RESET) while
idle, during arming and in both active modes. Expect 1/0 in SAFE and 0/1
when active. A mismatch invalidates the arm code, requests standby and
reset, and drops pending work. Treat `SAFE_UNVERIFIED` or a pin fault as
an abort. A pad reading cannot prove that the CAN controller is silent.
Follow the [isolated reset tests](../../../docs/interfaces/engineering-a/bench.md#fixture-reset-checks)
before connecting A. On the [Adafruit design](https://github.com/adafruit/Adafruit-RP2040-CAN-Bus-Feather-PCB/blob/main/Adafruit%20RP2040%20CAN%20Bus%20Feather.sch),
R18 pulls STBY low and R17 pulls RESET high. An RP2040-only reset can
leave a separately running MCP25625 active until firmware takes control.

Both active modes use normal one-shot Classical CAN. Verify a 16 MHz
oscillator and readback `CNF=40/ae/81` (500 kbit/s, 87.5%, SJW 2).
Normal controllers can ACK even frames discarded by acceptance filters
and signal errors. A listen-only analyzer cannot supply ACK. See the
[MCP25625 operating modes](https://www.microchip.com/content/dam/mchp/documents/OTH/ProductDocuments/DataSheets/MCP25625-CAN-Controller-Data-Sheet-20005282C.pdf#page=7).

## Fault evidence

USB loss detected by the firmware, mode or timing mismatch, message
error, controller warning, overflow, malformed hardware frame, failed TX
or missed deadline disarms the fixture. Preserve the first fault, status
and synchronized trace before any rearm. Check the independent analyzer
since USB output is best effort. Stop on unexpected traffic or missing
evidence. Never disconnect the peer to stop polling.

- `fault_pins` records the mismatch in hex (bit 0 STBY, bit 1 RESET).
  `watchdog_reset` reports the SDK reset indication on entry. Retain
  pre-reset evidence externally.
- Read `CANINTF`, `EFLG`, TEC and REC together. MERRF or ERRIF can trip the
  firmware even with EFLG zero. One observation counts once in
  `bus_errors`, including simultaneous flags. `overflow` counts affected
  observations, even if both RX buffers overflowed.
- Require observed completion of **each frame before 50 ms**. If TXREQ
  is already clear at a late check, the actual completion time is unknown.
  `late` is included in `timeout`. Neither late nor pending timeouts advance
  session or sample state. Do not sum these overlapping counts.
- Driver counters reset on arm. Protocol totals and `bus_errors` persist
  until reboot.

## Wire contract

- Accept standard data frames only. Discovery `700 → 701` (hex) checks
  version, node 1, D04 A boot prefix, journal range and increasing nonce.
  An older boot cannot replace the current session. These checks correlate
  observations on a controlled bus and provide no sender authentication.
- Use [D08](../../ihu/engineering_a/eps_health.md) on `6A0 → 6A1` only.
  Require HELLO, then firmware identity, then a query carrying this
  fixture's boot. Phases 0–3 mean idle, probed, greeted and identified.
  An in-session unsupported request, including A2, gets 7F/02. Never
  produce A3. Test power rejection offline only.
- One exchange at a time. Validate v1 CRC/COBS, 128-byte body bound,
  origin, full request and fragment token. Pace fragments at least 2 ms
  after TX completion. Use a strict 250 ms local budget from the first
  received request fragment. Verify the IHU's release-to-validation
  budget separately. Exact repeats return cached bytes without resampling
  or refreshing the session. Rejections use their own reply buffer and
  cannot change the accepted request number, cache or session clock.
- A successful discovery reply opens a separate 3 s HELLO window. It
  cannot renew a previous session. The previous session can expire while
  the new HELLO is arriving. A completed valid HELLO requires fresh identity.
- The session expires 3,250 ms after the first fragment of the last
  successful new exchange. This gives the third 1 Hz poll its 250 ms
  budget. It does not extend D08 freshness. The IHU clears freshness on
  a failed poll and still suspends after three consecutive failures.
- Synthetic values match [bench.py](../bench.py). The report counter
  advances only on final successful TX. Pack and charger conversion ages
  follow separate 1 s and 5 s clocks. PB15 commanded state is always low.
  The synthetic discharge bit grants no permission to power a load.
