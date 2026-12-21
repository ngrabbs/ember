# BQ-02 single-shot CAN A source · LC3103 STM A

**Isolated fixture development only. Hardware qualification open.** This image
lets the operator test the [dedicated CAN Feather](../../eps/bench_peer/README.md)
before attaching Engineering A. It replaces the independent source in the
[fixture reset checks](../../../docs/interfaces/engineering-a/bench.md#fixture-reset-checks).
Keep it physically separate from the spacecraft. Never use the legacy LC3103
IHU application or the dual-node speed/stress builds for these checks.

## Build and verify offline

Use a clean checkout, Arm GNU embedded GCC with newlib-nano, CMake, Ninja,
Python 3.10+ and a host C11 compiler with ASan/UBSan. The standalone CMake
project uses the same pinned CMSIS and STM32 HAL dependencies, linker script
and toolchain as the [LC3103 port](../stm32/README.md). It excludes the IHU
application, FreeRTOS, Engineering A assignment and boot records, power
control and RF. Only the dedicated source boot page can receive writes.
The only CAN driver linked is the ST FDCAN driver. The image has no raw
frame command, periodic transmit task or automatic retry.

Run from the repository root. Use the synthetic settings below for the
emulator only. The last command needs Unicorn 2 and arm-none-eabi-nm.

```sh
python3 firmware/eps/bench_peer/tests/test_peer.py -v
build=../bq02-probe-model
cmake -S firmware/ihu/lc3103_probe -B "$build" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/firmware/ihu/stm32/arm-none-eabi.cmake" \
  -DLC3103_UID=112233445566778899aabbcc -DBQ02_REVISION=1 \
  $(python3 firmware/transceiver/source_identity.py --cmake-args)
cmake --build "$build" --target lc3103-probe
shasum -a 256 "$build"/lc3103-probe.{elf,bin}
python3 firmware/ihu/tests/lc3103_probe_arm.py "$build"
```

The full qualification runner includes the host parser and real Feather
responder tests. The separate ARM test executes the linked C and ST HAL
with modeled registers. Both leave physical timing and ACK unverified.

For a proposed physical build, repeat configuration and build in a separate
private directory. Use the independently verified **LC3103 STM A** UID
(three 32-bit words in increasing-address order, each eight hex digits)
and the Feather's decimal assignment revision. Treat the cache, generated
header and binaries as controlled records. Record the clean Git revision,
hashes and configuration outside Git. A UID mismatch locks the generator.
The operator must also verify board and position before any programming.
Keep an image backup, restore plan and separate programming approval.
Do not program Engineering A with this image.

## Source boot page

**Separate commissioning required.** The synthetic test supplies a modeled
page. The ELF and BIN omit it. A board with an erased page stays LOCKED.
Before approving a physical build, check ownership of the entire flash
range against the saved LC3103 application and restore plan. This page
may contain legacy code. Never erase it as part of a routine image update.

- Reserve one 2 KiB page at `0x08003800–0x08003fff` on the dedicated
  512 KiB B1 with bank swap disabled. The linker enforces the image
  boundary. The generator has no page erase or option-byte write path.
- Under the separate programming approval, assign a fresh series byte
  (1–254) in the fixture log. Provision only the first eight bytes of an
  erased page, in address order, as ASCII `BQ02SRC` followed by the raw
  series byte. For example, the emulator uses `42 51 30 32 53 52 43 01`.
  Verify readback. Leave the remaining doublewords erased. Writing FF
  padding can consume their ECC bits. See [ST RM0444, flash programming](https://www.st.com/resource/en/reference_manual/rm0444-stm32g0x1-advanced-armbased-32-bit-mcus-stmicroelectronics.pdf#page=73).
- Each eligible startup, including watchdog recovery, consumes one of
  255 slots. The generator appends and verifies a single doubleword before
  issuing codes. The low word is `0x42510000 | (series << 8) | slot` and
  the high word is its complement. `source_boot` is the series and slot in
  hex. Check that it advances across every reset. The Feather has its own
  independent boot ID.
- Stop on invalid, sparse or exhausted records, programming faults, ECC
  faults, or any interrupted update. Preserve the page and review before
  recommissioning. Never restore an earlier counter, reuse a series, or
  erase the counter to clear a fault. If the page is lost or full, require
  a newly recorded series under fresh approval. Retire the fixture from
  this procedure when the series space is exhausted.

## Wiring and prerequisites

Follow [BQ-01](../../../docs/interfaces/engineering-a/bench.md#bq-01--unpowered-configuration)
and the instrument and abort plan. Verify the actual assembly, supply
direction and probe wiring first. No hardware release is implied.

Use the **LC3103 B1 STM A** assembly only. Confirm U6 is the
STM32G0B1KET6N. Exclude the C1 variant with a different UART mapping.
Disconnect Engineering A, EPS, solar, battery, Y24, Walter and payload.
Verify fitted headers, pin 1 orientation and continuity with power removed.

| B1 connection | Isolated fixture check |
|---|---|
| JP3, JP4, JP2 | Verify the actual JP3 feed against the approved single-supply diagram. Leave JP4 and JP2 open. Keep CAN B disconnected. Check for alternate feeds to STM B including R42, UART, SWD and stack wiring. Verify B stays unpowered. U3 shares CAN A and could invalidate ACK attribution. |
| J9.4 PD2 RX, J9.5 PD3 TX | Connect isolated 3.3 V adapter TX to J9.4 and RX to J9.5. Check the reference path. Leave adapter power disconnected. Use 115200 8N1 and a separate Feather USB console with DTR asserted. |
| J8.6 PA11 RXD, J8.7 PA12 TXD | Logic probes at U7 pins 4 and 1 respectively. Capture J8.7 for ACK and error attribution. Keep the CAN cable on the bus side of U7. |
| U7 TCAN337, R49 | Verify the fitted part and pin 8 silent input. The B1 BOM fits R49 (0 Ω to ground) despite the schematic DNP mark. Resolve any mismatch before use. |
| H1.1 CAN L, H1.3 CAN H, H2.29–32 reference | Verify U7.6 to L and U7.7 to H. Connect L to L and H to H over a short 120 Ω twisted pair with a common reference. No stack power connection. |
| JP1 and R43 | Use one measured 120 Ω end here, or open JP1 and fit one external plug. Use Feather Term at the opposite end. Expect about 60 Ω across H/L unpowered. Keep the short analyzer tap unterminated and listen-only. |

Start synchronized capture before power-up. Record source TXD and
differential CAN with Feather GP16, GP18, both rails, reset stimulus and
both consoles. Check idle TXD high and no drive or ACK at startup, reset
or while waiting for input. Confirm the passive observer supplies no ACK.

## Run one shot

Classical CAN A only, 11-bit data frames, eight bytes, 500 kbit/s.
FDCAN1 uses HSI16/PCLK, divider 1, prescaler 2, 13+2 segments, SJW 2,
87.5% sample and NBTP `02010c01`. Verify the physical clock and bit time.
PA12 stays recessive as GPIO outside the shot. PB1 stays recessive.
FDCAN is held in peripheral reset between shots. Each shot checks the
clock, timing, normal mode and disabled auto-retransmission (DAR), then
requires a quiet bus before connecting TX and submitting one request.

SAFE requires both TX GPIO output modes, both pad inputs high and the
FDCAN reset bit set. The source checks on entry, while idle, before
issuing or using a code and after shutdown. A mismatch reasserts inhibition,
invalidates the code and locks the source. The first `idle_fault` mask
uses hex 01/02 for PA12 mode/low, 04/08 for PB1 mode/low and 10 for
released reset. INHIBIT invalidates a shot even if TX completed.

Enter one line at a time, LF or CRLF. Wait for output before typing again.
UART loss or a malformed line invalidates the code. Additional input in
the active window can invalidate the measurement. The interlock limits
accidental reuse and provides no authentication.

| LC3103 input | Action |
|---|---|
| `status` | Check source SHA, dirty=0, revision, uid_match=1 and SAFE. Get a new single-use eight-digit lowercase hex code. Zero is unusable. |
| `safe` | Invalidate the waiting code. This does not clear a fault. |
| `pulse <code>` | Submit 0x310 with ASCII BQ02 and a big-endian 32-bit shot count. The Feather filters this ID. Check physical ACK only. |
| `discover <code> <boot>` | Submit node 1 discovery on 0x700 with an increasing 16-bit nonce and synthetic A origin (revision shifted left 12, slot zero). Use the Feather's current nonzero eight-digit lowercase hex boot ID. Accept only a matching 0x701 version, node, nonce and boot. |

Wait at least 2 s after startup and after each shot before requesting a
code. The high four hex digits match `source_boot`. The low four count
issues within that boot. A code expires in 30 s and every completed line
consumes it. Code and shot counters never wrap into reuse. Flush terminals
after reset. Verify a replayed command from a previous boot is refused
on the isolated fixture with no TXD activity. After source reset,
restart the **isolated** Feather before more discovery because it retains
the previous nonce across disarm. Establish a new boot and record it.
No synthetic discovery may reach a real bus.

| Feather condition | Pulse | Discovery |
|---|---|---|
| SAFE, including reset silence checks | NO_ACK | Use pulse only |
| ACK_ONLY | ACK | ACK_NO_REPLY |
| EPS_READ_ONLY | ACK | ACK_REPLY with the recorded boot |

Obtain the Feather's own arm code separately and follow its
[console guide](../../eps/bench_peer/README.md#operator-console). For the
reset cases use an independent, approved trigger or delay setup to vary
the shot relative to reset. Verify the ACK slot actually falls in each
interval of interest. A gap in coverage stays open. The source cannot
reset the Feather. Never infer reset silence from a quiet, unprobed bus.

## Interpret the evidence

- Match the shot sequence, ID and `last_result` to the captured command.
  Refused lines and status retain the previous result. `submitted` records
  a local TX request. Require observed completion before 50 ms. `ack_seen`
  requires the selected TXBTO bit and clean completion. Confirm a dominant
  ACK slot separately with source TXD recessive. The passive observer
  must never supply the ACK.
- Require a quiet, clean start. NO_ACK requires the selected cancellation
  bit alone, no successful TX or RX, PEA, ACK error (LEC 3) and exactly
  `tx_ECR=00010008` (CEL 1, REC 0, TEC 8). Check this provisional
  signature against physical captures. The source can send an error flag
  on a missing ACK. Use TXD to distinguish it from Feather drive. Mixed
  errors, missing counts, arbitration loss or late TX are inconclusive.
- Preserve the entire report. `first_*` holds the first error sample when
  `error_seen=1`. `tx_*` holds the TX boundary when `tx_sampled=1`.
  Unprefixed IR/PSR/ECR show the last sample before reset. Reading PSR
  sets LEC to 7 and reading ECR clears CEL. Expect final ECR 00000008
  after a single ACK error. See [ST RM0444 §§36.4.12–13](https://www.st.com/resource/en/reference_manual/rm0444-stm32g0x1-advanced-armbased-32-bit-mcus-stmicroelectronics.pdf#page=1223).
- Require an empty RX FIFO and no new-message flag through the first
  observed TX completion. Preexisting traffic blocks setup or submission.
  EARLY_RX locks a run when RX precedes or coincides with that boundary.
  Even an exact nonce and boot match cannot resolve ambiguous ordering.
- Discovery stays active to acknowledge the reply for up to 250 ms from
  submission. ACK_NO_REPLY records that the request succeeded without a
  validated response in that window. This is a fixture observation window,
  separate from IHU inventory timing. Use independent capture for extra
  traffic outside the window. All local times are unsigned microseconds.
- On LOCKED, unexpected ACK, missing evidence, extra drive, timing error
  or a mismatch with the table, stop. Keep the first register snapshot,
  trigger offsets and traces for review. No automatic recovery. A watchdog
  reset invalidates the run. Check the reset flags on the next status.
  Verify the PA12 transition, actual reset silence and termination on the
  bench before accepting any result.

Power down and remove the source. Restart the Feather to clear synthetic
history before a fresh primary run. Restore the two end terminations and
repeat the unpowered checks. Keep SVC-02, physical EPS switching and RF
transmission on hold.
