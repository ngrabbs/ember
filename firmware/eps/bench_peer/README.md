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
polls, HELLO loss and restart. The separate multi-peer soak uses the
Python EPS model. Neither run models physical ACK or propagation delay.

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

Expect GP16 high and GP18 low in SAFE. Verify reset behavior, ACK absence
and pins on the actual Feather, including before the application starts.
Both active modes use normal one-shot Classical CAN. Verify a 16 MHz
oscillator and readback `CNF=40/ae/81` (500 kbit/s, 87.5%, SJW 2).
Normal controllers can ACK even frames discarded by acceptance filters
and signal errors. A listen-only analyzer cannot supply ACK. See the
[MCP25625 operating modes](https://www.microchip.com/content/dam/mchp/documents/OTH/ProductDocuments/DataSheets/MCP25625-CAN-Controller-Data-Sheet-20005282C.pdf#page=7).

A USB disconnect observed by the firmware, mode or timing mismatch,
controller warning, overflow, malformed hardware frame, TX failure or
reply deadline fault returns the fixture to SAFE. The watchdog resets a
stalled application. Preserve the first fault and counter readings before
rearming. CAN counters reset on arm. Protocol totals persist until reboot.
Check the independent analyzer since USB output is best effort. Abort on
unexpected traffic or missing evidence. Never use a disconnect as the
normal way to stop polling.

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
  or refreshing the session. Require rediscovery after 3 s of inactivity.
- Synthetic values match [bench.py](../bench.py). The report counter
  advances only on final successful TX. Pack and charger conversion ages
  follow separate 1 s and 5 s clocks. PB15 commanded state is always low.
  The synthetic discharge bit grants no permission to power a load.
