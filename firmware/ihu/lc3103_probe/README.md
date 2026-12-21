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
application, FreeRTOS, assignments, journal writes, power control and RF.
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

## Wiring and prerequisites

Follow [BQ-01](../../../docs/interfaces/engineering-a/bench.md#bq-01--unpowered-configuration)
and the instrument and abort plan. Verify the actual assembly, supply
direction and probe wiring first. No hardware release is implied.

- One independently supplied LC3103 STM A only. Verify STM B unpowered
  without backfeed, including UART/SWD. A second active transceiver can
  invalidate ACK attribution. Leave CAN B disconnected and JP2 open.
  Disconnect Engineering A, EPS, solar, battery, Y24, Walter and payload.
- Use isolated 3.3 V UART, 115200 8N1, no adapter supply. J9.5 PD3 goes
  to adapter RX and J9.4 PD2 to adapter TX. Check the reference path.
  Use separate terminals for this UART and Feather USB with DTR asserted.
- Verify the fitted CAN A transceiver and connector continuity. PA11 RX
  and PA12 TX are logic signals. Connect the **transceiver bus side**
  L to L, H to H, plus common reference. Use short 120 Ω twisted pair.
  Verify one 120 Ω end at LC3103 (measured JP1 branch or external plug
  with JP1 open) and one at Feather Term. With power removed expect about
  60 Ω total. Keep the short analyzer tap unterminated and listen-only.
- Use a scope to capture source TXD and differential CAN with Feather
  GP16, GP18, both rails and reset stimulus. Save both console logs and
  instrument traces. Start capture before power-up. Verify idle source
  TXD high, no drive or ACK at startup, reset or while waiting for input.

## Run one shot

Classical CAN A only, 11-bit data frames, eight bytes, 500 kbit/s.
FDCAN1 uses HSI16/PCLK, divider 1, prescaler 2, 13+2 segments, SJW 2,
87.5% sample and NBTP `02010c01`. Verify the physical clock and bit time.
PA12 stays recessive as GPIO outside the shot. PB1 stays recessive.
FDCAN is held in peripheral reset between shots. Each shot checks the
clock, timing, normal mode and disabled auto-retransmission (DAR), then
requires a quiet bus before connecting TX and submitting one request.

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

A code expires in 30 s. Wait at least 2 s after completion before getting
another code. A new status replaces the previous code. Flush terminals
after reset. Sequence exhaustion blocks further shots. After source reset,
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
- NO_ACK requires cancellation with an ACK protocol error (LEC 3) and no
  successful TX. The source itself may send an error flag on a missing ACK.
  Distinguish it from Feather drive using TXD. Arbitration loss, other
  errors and a pending or late completion are inconclusive. See
  [ST RM0444, FDCAN DAR](https://www.st.com/resource/en/reference_manual/rm0444-stm32g0x1-advanced-armbased-32bit-mcus-stmicroelectronics.pdf#page=1194).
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
